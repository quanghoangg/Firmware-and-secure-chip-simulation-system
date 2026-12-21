#include <cctype>
#include <cerrno>
#include <charconv>
#include <csignal>
#include <cstdint>
#include <fcntl.h>
#include <iostream>
#include <poll.h>
#include <string>
#include <string_view>
#include <sys/stat.h>
#include <unistd.h>

#include "Vvp_top.h"
#include "Vvp_top__Dpi.h"
#include "iso14443_reader.h"
#include "iso7816_reader.h"

extern "C" {
bool cccd_uart0_rx_pending(void);
void cccd_uart0_set_rx_enabled(bool enabled);
}

#ifndef CCCD_DEFAULT_LOG_UART0
#define CCCD_DEFAULT_LOG_UART0 "uart0.log"
#endif
#ifndef CCCD_DEFAULT_LOG_UART1
#ifdef CCCD_DEFAULT_LOG
#define CCCD_DEFAULT_LOG_UART1 CCCD_DEFAULT_LOG
#else
#define CCCD_DEFAULT_LOG_UART1 "uart1.log"
#endif
#endif

namespace {

volatile std::sig_atomic_t stop_requested = 0;

void Stop(int) { stop_requested = 1; }

struct Options {
  std::string flash;
  std::string uart0_log = CCCD_DEFAULT_LOG_UART0;
  std::string uart1_log = CCCD_DEFAULT_LOG_UART1;
  std::uint64_t cycles = 0;
  bool auto_run = false;
  bool iso = false;
  bool nfc = false;
};

void PrintUsage(std::ostream &out) {
  out << "Usage: cccd-vp [--run] [--iso] [--nfc] [--flash FW.bin] [--uart-log FILE] [--uart0-log FILE] [--cycles COUNT]\n";
}

void PrintPrompt() {
  std::cout << "vp:>> " << std::flush;
}

void PrintHelp() {
  std::cout << "Commands:\n"
            << "  r, run     Start or resume simulation\n"
            << "  p, pause   Pause simulation\n"
            << "  reset      Reset chip for normal flash boot (boot_mode=0)\n"
            << "  boot       Reset chip into UART0 bootloader (boot_mode=1)\n"
            << "  iso        Start built-in ISO 7816-3 contact reader test\n"
            << "  nfc        Start built-in ISO 14443A contactless reader test\n"
            << "  s, status  Show simulation state, cycle count, rst_ni, boot_mode, iso, and nfc\n"
            << "  h, help    Show this help message\n"
            << "  q, quit    Exit simulator\n";
}

std::string NormalizeCommand(std::string_view raw) {
  std::size_t start = 0;
  while (start < raw.size() &&
         std::isspace(static_cast<unsigned char>(raw[start])) != 0) {
    ++start;
  }
  std::size_t end = raw.size();
  while (end > start &&
         std::isspace(static_cast<unsigned char>(raw[end - 1])) != 0) {
    --end;
  }
  std::string result;
  result.reserve(end - start);
  for (std::size_t i = start; i < end; ++i) {
    result.push_back(
        static_cast<char>(std::tolower(static_cast<unsigned char>(raw[i]))));
  }
  return result;
}

int TryOpenControllingTty() {
  int fd = -1;
  do {
    fd = open("/dev/tty", O_RDONLY | O_CLOEXEC);
  } while (fd < 0 && errno == EINTR);
  return fd;
}

int OpenConsoleFd(bool &owns_fd) {
  owns_fd = false;
  if (isatty(STDIN_FILENO) != 0) {
    return STDIN_FILENO;
  }

  bool try_tty = false;
  struct stat st {};
  if (fstat(STDIN_FILENO, &st) != 0) {
    try_tty = true;
  } else if (S_ISCHR(st.st_mode)) {
    // Non-TTY character device such as /dev/null (e.g. under cmake --workflow).
    try_tty = true;
  } else if (S_ISFIFO(st.st_mode) || S_ISSOCK(st.st_mode)) {
    pollfd pfd{};
    pfd.fd = STDIN_FILENO;
    pfd.events = POLLIN;
    int ready = 0;
    do {
      ready = poll(&pfd, 1, 0);
    } while (ready < 0 && errno == EINTR);
    if (ready > 0 && (pfd.revents & POLLIN) == 0 &&
        (pfd.revents & (POLLHUP | POLLERR | POLLNVAL)) != 0) {
      try_tty = true;
    }
  }

  if (try_tty) {
    const int tty_fd = TryOpenControllingTty();
    if (tty_fd >= 0) {
      owns_fd = true;
      return tty_fd;
    }
  }
  return STDIN_FILENO;
}

struct ConsoleHandle {
  int fd = STDIN_FILENO;
  bool owned = false;

  void Reset(int new_fd, bool new_owned) {
    if (owned && fd >= 0) {
      close(fd);
    }
    fd = new_fd;
    owned = new_owned;
  }

  ~ConsoleHandle() {
    if (owned && fd >= 0) {
      close(fd);
    }
  }
};

bool ParseOptions(int argc, char **argv, Options &options) {
  for (int i = 1; i < argc; ++i) {
    const std::string_view option = argv[i];
    if (option == "--run") {
      options.auto_run = true;
      continue;
    }
    if (option == "--iso") {
      options.iso = true;
      continue;
    }
    if (option == "--nfc" || option == "--nfc-full") {
      options.nfc = true;
      continue;
    }
    if (i + 1 == argc) {
      return false;
    }
    const std::string_view value = argv[++i];
    if (option == "--flash") {
      options.flash = value;
    } else if (option == "--uart-log") {
      options.uart1_log = value;
    } else if (option == "--uart0-log") {
      options.uart0_log = value;
    } else if (option == "--cycles") {
      const auto parsed = std::from_chars(value.begin(), value.end(), options.cycles);
      if (parsed.ec != std::errc{} || parsed.ptr != value.end()) {
        return false;
      }
    } else {
      return false;
    }
  }
  return true;
}

}  // namespace

int main(int argc, char **argv) {
  if (argc == 2 && std::string_view(argv[1]) == "--help") {
    PrintUsage(std::cout);
    return 0;
  }

  Options options;
  if (!ParseOptions(argc, argv, options)) {
    PrintUsage(std::cerr);
    return 2;
  }
  std::signal(SIGINT, Stop);
  std::signal(SIGTERM, Stop);

  VerilatedContext context;
  const std::string uart0_plusarg = "+UARTDPI_LOG_uart0=" + options.uart0_log;
  const std::string uart1_plusarg = "+UARTDPI_LOG_uart1=" + options.uart1_log;
  const char *sim_args[] = {argv[0], uart0_plusarg.c_str(), uart1_plusarg.c_str()};
  context.commandArgs(3, sim_args);

  Vvp_top top{&context};
  top.clk_i = 0;
  top.boot_mode_i = 0;
  top.card_clk_i = 0;
  top.card_rst_ni = 0;
  top.reader_drive_low_i = 0;
  top.rf_clk_i = 0;
  top.rf_field_i = 0;
  top.rf_rx_i = 1;
  // Drive a reset edge even when Ibex is holding its internal clock gated.
  top.rst_ni = 1;
  top.eval();
  top.rst_ni = 0;
  top.eval();

  if (!options.flash.empty()) {
    const svScope scope = svGetScopeFromName("TOP.vp_top.u_soc");
    if (scope == nullptr) {
      std::cerr << "Cannot locate the flash loader in vp_top.u_soc\n";
      top.final();
      return 1;
    }
    svSetScope(scope);

    if (!cccd_load_flash(options.flash.c_str())) {
      std::cerr << "Cannot load flash image (unreadable, empty or oversized): " << options.flash << '\n';
      top.final();
      return 2;
    }
  }

  constexpr std::uint64_t reset_cycles = 8;
  constexpr std::uint64_t console_poll_interval = 2048;
  constexpr std::uint64_t uart0_poll_interval = 1024;
  constexpr int paused_poll_ms = 50;

  std::uint64_t cycle = 0;
  std::uint64_t reset_remaining = reset_cycles;
  bool running = options.auto_run;
  bool in_boot_mode = false;
  bool iso_active = options.iso;
  bool nfc_pending = options.nfc && options.iso;
  bool nfc_active = options.nfc && !options.iso;
  const bool iso_exit_on_done = options.iso && !options.nfc;
  const bool nfc_exit_on_done = options.nfc;
  cccd_uart0_set_rx_enabled(false);
  bool owns_console_fd = false;
  ConsoleHandle console{OpenConsoleFd(owns_console_fd), owns_console_fd};
  bool stdin_open = true;
  bool saw_any_input = false;
  bool tried_tty_fallback = console.owned || (isatty(console.fd) != 0);
  std::string line_buf;
  int result = 0;
  Iso7816Reader reader;
  auto reader_result = Iso7816Reader::Result::Running;
  Iso14443Reader nfc_reader;
  auto nfc_result = Iso14443Reader::Result::Running;

  auto deactivate_iso = [&]() {
    iso_active = false;
    reader = Iso7816Reader{};
    reader_result = Iso7816Reader::Result::Running;
    top.card_clk_i = 0;
    top.card_rst_ni = 0;
    top.reader_drive_low_i = 0;
    top.eval();
  };

  auto deactivate_nfc = [&]() {
    nfc_active = false;
    nfc_reader = Iso14443Reader{};
    nfc_result = Iso14443Reader::Result::Running;
    top.rf_clk_i = 0;
    top.rf_field_i = 0;
    top.rf_rx_i = 1;
    top.eval();
  };

  auto activate_nfc = [&]() {
    nfc_reader = Iso14443Reader{};
    nfc_result = Iso14443Reader::Result::Running;
    top.rf_clk_i = 0;
    top.rf_field_i = 0;
    top.rf_rx_i = 1;
    top.eval();
    nfc_active = true;
  };

  auto trigger_reset = [&](bool boot_mode) {
    in_boot_mode = boot_mode;
    iso_active = false;
    reader = Iso7816Reader{};
    reader_result = Iso7816Reader::Result::Running;
    nfc_active = false;
    nfc_pending = false;
    nfc_reader = Iso14443Reader{};
    nfc_result = Iso14443Reader::Result::Running;
    cccd_uart0_set_rx_enabled(boot_mode);
    top.boot_mode_i = boot_mode ? 1 : 0;
    top.card_clk_i = 0;
    top.card_rst_ni = 0;
    top.reader_drive_low_i = 0;
    top.rf_clk_i = 0;
    top.rf_field_i = 0;
    top.rf_rx_i = 1;
    if (!top.rst_ni) {
      top.rst_ni = 1;
      top.eval();
    }
    top.rst_ni = 0;
    top.eval();
    reset_remaining = reset_cycles;
  };

  auto dispatch_command = [&](std::string_view raw_line) {
    const std::string cmd = NormalizeCommand(raw_line);
    if (cmd.empty()) {
      PrintPrompt();
      return;
    }
    if (cmd == "r" || cmd == "run") {
      if (!running) {
        running = true;
        std::cout << "Running...\n";
      }
      PrintPrompt();
    } else if (cmd == "p" || cmd == "pause") {
      running = false;
      std::cout << "Paused at cycle " << cycle << ".\n";
      PrintPrompt();
    } else if (cmd == "reset") {
      trigger_reset(false);
      running = true;
      std::cout << "Resetting chip (normal boot)...\n";
      PrintPrompt();
    } else if (cmd == "boot") {
      trigger_reset(true);
      running = true;
      std::cout << "Resetting chip into UART0 bootloader...\n";
      PrintPrompt();
    } else if (cmd == "iso") {
      reader = Iso7816Reader{};
      reader_result = Iso7816Reader::Result::Running;
      top.card_clk_i = 0;
      top.card_rst_ni = 0;
      top.reader_drive_low_i = 0;
      top.eval();
      iso_active = true;
      running = true;
      std::cout << "Starting ISO7816 reader session...\n";
      PrintPrompt();
    } else if (cmd == "nfc") {
      activate_nfc();
      running = true;
      std::cout << "Starting ISO14443A reader session...\n";
      PrintPrompt();
    } else if (cmd == "s" || cmd == "status") {
      std::cout << (running ? "RUNNING" : "PAUSED")
                << " cycle=" << cycle
                << " rst_ni=" << static_cast<int>(top.rst_ni)
                << " boot_mode=" << static_cast<int>(top.boot_mode_i)
                << " iso=" << (iso_active ? "ACTIVE" : "IDLE")
                << " nfc=" << (nfc_active ? "ACTIVE" : "IDLE") << '\n';
      PrintPrompt();
    } else if (cmd == "h" || cmd == "help") {
      PrintHelp();
      PrintPrompt();
    } else if (cmd == "q" || cmd == "quit") {
      stop_requested = 1;
    } else {
      std::cout << "Unknown command: '" << cmd << "'. Type 'h' for help.\n";
      PrintPrompt();
    }
  };

  auto poll_console = [&](int timeout_ms) {
    if (!stdin_open || stop_requested) {
      return;
    }
    pollfd pfd{};
    pfd.fd = console.fd;
    pfd.events = POLLIN;
    const int ready = poll(&pfd, 1, timeout_ms);
    if (ready < 0) {
      if (errno == EINTR) {
        return;
      }
      stdin_open = false;
      if (!running) {
        stop_requested = 1;
      }
      return;
    }
    if (ready == 0) {
      return;
    }

    bool saw_eof = false;
    if ((pfd.revents & POLLIN) != 0) {
      char buf[256];
      ssize_t n = 0;
      do {
        n = read(console.fd, buf, sizeof(buf));
      } while (n < 0 && errno == EINTR && !stop_requested);

      if (n > 0) {
        saw_any_input = true;
        line_buf.append(buf, static_cast<std::size_t>(n));
        std::size_t nl = 0;
        while (!stop_requested && (nl = line_buf.find('\n')) != std::string::npos) {
          const std::string line = line_buf.substr(0, nl);
          line_buf.erase(0, nl + 1);
          dispatch_command(line);
        }
      } else if (n == 0) {
        saw_eof = true;
      } else if (errno != EINTR) {
        saw_eof = true;
      }
    } else if ((pfd.revents & (POLLHUP | POLLERR | POLLNVAL)) != 0) {
      saw_eof = true;
    }

    if (saw_eof) {
      if (!stop_requested && !line_buf.empty()) {
        const std::string tail = std::move(line_buf);
        line_buf.clear();
        dispatch_command(tail);
      }
      if (!running && !stop_requested && !saw_any_input && !tried_tty_fallback) {
        tried_tty_fallback = true;
        const int tty_fd = TryOpenControllingTty();
        if (tty_fd >= 0) {
          console.Reset(tty_fd, true);
          return;
        }
      }
      stdin_open = false;
      if (!running && !stop_requested) {
        std::cout << '\n';
        stop_requested = 1;
      }
    }
  };

  if (!running) {
    std::cout << "Type 'r' + Enter to run, 'h' for help.\n";
    PrintPrompt();
  }

  while (!stop_requested && !context.gotFinish()) {
    if (!running) {
      poll_console(paused_poll_ms);
      continue;
    }

    if (stdin_open && (cycle % console_poll_interval) == 0) {
      poll_console(0);
      if (stop_requested || !running) {
        continue;
      }
    }

    if (!in_boot_mode && reset_remaining == 0 &&
        (cycle % uart0_poll_interval) == 0 && cccd_uart0_rx_pending()) {
      trigger_reset(true);
      std::cout << "\n[VP] UART0 upload detected -> resetting chip into bootloader.\n";
      PrintPrompt();
    }

    if (reset_remaining > 0) {
      --reset_remaining;
    } else if (!top.rst_ni) {
      top.rst_ni = 1;
    }

    context.timeInc(1);
    top.clk_i = 1;
    top.eval();
    context.timeInc(1);
    top.clk_i = 0;
    top.eval();

    if (top.rst_ni && top.cpu_fault_o) {
      std::cerr << "Ibex reported a fault at cycle " << cycle << '\n';
      result = 1;
      break;
    }
    if (top.rst_ni && iso_active) {
      // This fixture runs reader CLK at half the SoC clock, 3.6864 MHz.
      top.card_clk_i = !top.card_clk_i;
      top.eval();
      if (top.card_clk_i) {
        reader_result = reader.Tick(top);
        if (reader_result != Iso7816Reader::Result::Running) {
          const auto completed = reader_result;
          deactivate_iso();
          if (completed != Iso7816Reader::Result::Passed) {
            if (options.iso) {
              result = 1;
              break;
            }
            PrintPrompt();
          } else if (nfc_pending) {
            nfc_pending = false;
            activate_nfc();
          } else if (iso_exit_on_done) {
            result = 0;
            break;
          } else {
            PrintPrompt();
          }
        }
      }
    }
    if (top.rst_ni && nfc_active) {
      // Tick rf_clk_i at 2 rising edges per SoC clk_i cycle (~14.7 MHz async carrier).
      for (int rf_edge = 0; rf_edge < 2 && nfc_active; ++rf_edge) {
        top.rf_clk_i = 1;
        top.eval();
        nfc_result = nfc_reader.Tick(top);
        if (nfc_result != Iso14443Reader::Result::Running) {
          const auto completed = nfc_result;
          deactivate_nfc();
          if (nfc_exit_on_done) {
            result = completed == Iso14443Reader::Result::Passed ? 0 : 1;
            break;
          }
          PrintPrompt();
          break;
        }
        top.rf_clk_i = 0;
        top.eval();
      }
      if (nfc_exit_on_done && !nfc_active) {
        break;
      }
    }
    ++cycle;
    if (options.cycles != 0 && cycle == options.cycles) {
      break;
    }
  }

  if ((options.iso || options.nfc) && result == 0 && !stop_requested &&
      (iso_active || nfc_active || nfc_pending)) {
    if (iso_active) {
      std::cerr << "ISO7816 session incomplete\n";
    }
    if (nfc_active || nfc_pending) {
      std::cerr << "ISO14443 session incomplete\n";
    }
    result = 1;
  }

  top.final();
  return result;
}
