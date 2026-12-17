#include <cctype>
#include <cerrno>
#include <charconv>
#include <csignal>
#include <cstdint>
#include <iostream>
#include <poll.h>
#include <string>
#include <string_view>
#include <unistd.h>

#include "Vvp_top.h"
#include "Vvp_top__Dpi.h"
#ifdef CCCD_ISO7816_READER
#include "iso7816_reader.h"
#endif

namespace {

volatile std::sig_atomic_t stop_requested = 0;

void Stop(int) { stop_requested = 1; }

struct Options {
  std::string flash;
  std::string uart_log = CCCD_DEFAULT_LOG;
  std::uint64_t cycles = 0;
  bool auto_run = false;
};

void PrintUsage(std::ostream &out) {
  out << "Usage: cccd-vp [--run] [--flash FW.bin] [--uart-log FILE] [--cycles COUNT]\n";
}

void PrintPrompt() {
  std::cout << "vp:>> " << std::flush;
}

void PrintHelp() {
  std::cout << "Commands:\n"
            << "  r, run     Start or resume simulation\n"
            << "  p, pause   Pause simulation\n"
            << "  reset      Reset chip into boot_rom (keeps UART PTY open)\n"
            << "  s, status  Show simulation state, cycle count, and rst_ni\n"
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

bool ParseOptions(int argc, char **argv, Options &options) {
  for (int i = 1; i < argc; ++i) {
    const std::string_view option = argv[i];
    if (option == "--run") {
      options.auto_run = true;
      continue;
    }
    if (i + 1 == argc) {
      return false;
    }
    const std::string_view value = argv[++i];
    if (option == "--flash") {
      options.flash = value;
    } else if (option == "--uart-log") {
      options.uart_log = value;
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
  const std::string uart_plusarg = "+UARTDPI_LOG_uart0=" + options.uart_log;
  const char *sim_args[] = {argv[0], uart_plusarg.c_str()};
  context.commandArgs(2, sim_args);

  Vvp_top top{&context};
  top.clk_i = 0;
  top.card_clk_i = 0;
  top.card_rst_ni = 0;
  top.reader_drive_low_i = 0;
  // Drive a reset edge even when Ibex is holding its internal clock gated.
  top.rst_ni = 1;
  top.eval();
  top.rst_ni = 0;
  top.eval();

  if (!options.flash.empty()) {
    const svScope scope = svGetScopeFromName("TOP.vp_top");
    if (scope == nullptr) {
      std::cerr << "Cannot locate the flash loader in vp_top\n";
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
  constexpr int paused_poll_ms = 50;

  std::uint64_t cycle = 0;
  std::uint64_t reset_remaining = reset_cycles;
  bool running = options.auto_run;
  bool stdin_open = true;
  std::string line_buf;
  int result = 0;
#ifdef CCCD_ISO7816_READER
  Iso7816Reader reader;
  auto reader_result = Iso7816Reader::Result::Running;
#endif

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
      top.card_clk_i = 0;
      top.card_rst_ni = 0;
      top.reader_drive_low_i = 0;
      if (!top.rst_ni) {
        top.rst_ni = 1;
        top.eval();
      }
      top.rst_ni = 0;
      top.eval();
      reset_remaining = reset_cycles;
#ifdef CCCD_ISO7816_READER
      reader = Iso7816Reader{};
      reader_result = Iso7816Reader::Result::Running;
#endif
      running = true;
      std::cout << "Resetting chip...\n";
      PrintPrompt();
    } else if (cmd == "s" || cmd == "status") {
      std::cout << (running ? "RUNNING" : "PAUSED")
                << " cycle=" << cycle
                << " rst_ni=" << static_cast<int>(top.rst_ni) << '\n';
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
    pfd.fd = STDIN_FILENO;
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
        n = read(STDIN_FILENO, buf, sizeof(buf));
      } while (n < 0 && errno == EINTR && !stop_requested);

      if (n > 0) {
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
#ifdef CCCD_ISO7816_READER
    if (top.rst_ni) {
      // This fixture runs reader CLK at half the SoC clock, 3.6864 MHz.
      top.card_clk_i = !top.card_clk_i;
      top.eval();
      if (top.card_clk_i) {
        reader_result = reader.Tick(top);
        if (reader_result != Iso7816Reader::Result::Running) {
          result = reader_result == Iso7816Reader::Result::Passed ? 0 : 1;
          break;
        }
      }
    }
#endif
    ++cycle;
    if (options.cycles != 0 && cycle == options.cycles) {
      break;
    }
  }

#ifdef CCCD_ISO7816_READER
  if (result == 0 && !stop_requested && reader_result == Iso7816Reader::Result::Running) {
    std::cerr << "ISO7816 session incomplete\n";
    result = 1;
  }
#endif

  top.final();
  return result;
}
