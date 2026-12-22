#include <charconv>
#include <csignal>
#include <cstdint>
#include <iostream>
#include <string>
#include <string_view>

#include "Vvp_top.h"
#include "Vvp_top__Dpi.h"
#include "iso14443_reader.h"
#include "iso7816_reader.h"
#include "vp_console.h"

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

constexpr std::uint64_t kResetCycles = 8;
constexpr std::uint64_t kConsolePollInterval = 2048;
constexpr std::uint64_t kUart0PollInterval = 1024;
constexpr int kPausedPollMs = 50;
constexpr std::uint32_t kLifecycleDev = 0x5A5A5A5Au;
constexpr std::uint32_t kLifecycleProd = 0xA5A5A5A5u;
constexpr int kExitBootFatal = 3;

volatile std::sig_atomic_t stop_requested = 0;

void Stop(int) { stop_requested = 1; }

struct Options {
  std::string flash;
  std::string uart0_log = CCCD_DEFAULT_LOG_UART0;
  std::string uart1_log = CCCD_DEFAULT_LOG_UART1;
  std::uint64_t cycles = 0;
  std::uint32_t lifecycle = kLifecycleDev;
  bool auto_run = false;
  bool iso = false;
  bool nfc = false;
};

void PrintUsage(std::ostream &out) {
  out << "Usage: cccd-vp [--run] [--iso] [--nfc] [--flash FW.bin]"
         " [--lifecycle dev|prod|0xHEX]"
         " [--uart-log FILE] [--uart0-log FILE] [--cycles COUNT]\n";
}

bool ParseLifecycle(std::string_view value, std::uint32_t &out) {
  if (value == "dev") {
    out = kLifecycleDev;
    return true;
  }
  if (value == "prod") {
    out = kLifecycleProd;
    return true;
  }
  int base = 10;
  if (value.size() > 2 && value[0] == '0' && (value[1] == 'x' || value[1] == 'X')) {
    value.remove_prefix(2);
    base = 16;
  }
  const auto parsed = std::from_chars(value.begin(), value.end(), out, base);
  return parsed.ec == std::errc{} && parsed.ptr == value.end();
}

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
    } else if (option == "--lifecycle") {
      if (!ParseLifecycle(value, options.lifecycle)) {
        return false;
      }
    } else if (option == "--cycles") {
      const auto parsed =
          std::from_chars(value.begin(), value.end(), options.cycles);
      if (parsed.ec != std::errc{} || parsed.ptr != value.end()) {
        return false;
      }
    } else {
      return false;
    }
  }
  return true;
}

int LoadFlashImage(const std::string &path) {
  const svScope scope = svGetScopeFromName("TOP.vp_top.u_soc");
  if (scope == nullptr) {
    std::cerr << "Cannot locate the flash loader in vp_top.u_soc\n";
    return 1;
  }
  svSetScope(scope);

  if (!cccd_load_flash(path.c_str())) {
    std::cerr << "Cannot load flash image (unreadable, empty or oversized): "
              << path << '\n';
    return 2;
  }
  return 0;
}

void ResetIsoPins(Vvp_top &top) {
  top.card_clk_i = 0;
  top.card_rst_ni = 0;
  top.reader_drive_low_i = 0;
  top.eval();
}

void ResetNfcPins(Vvp_top &top) {
  top.rf_clk_i = 0;
  top.rf_field_i = 0;
  top.rf_rx_i = 1;
  top.eval();
}

class VpRunner {
 public:
  VpRunner(VerilatedContext &context, Vvp_top &top, const Options &options)
      : context_(context),
        top_(top),
        options_(options),
        running_(options.auto_run),
        iso_active_(options.iso),
        nfc_pending_(options.nfc && options.iso),
        nfc_active_(options.nfc && !options.iso),
        iso_exit_on_done_(options.iso && !options.nfc),
        nfc_exit_on_done_(options.nfc) {
    cccd_uart0_set_rx_enabled(false);
  }

  int Run() {
    auto dispatch = [this](VpConsole::Command cmd, std::string_view raw) {
      HandleCommand(cmd, raw);
    };

    if (!running_) {
      std::cout << "Type 'r' + Enter to run, 'h' for help.\n";
      VpConsole::PrintPrompt();
    }

    while (!stop_requested && !context_.gotFinish()) {
      if (!running_) {
        console_.Poll(kPausedPollMs, running_, stop_requested, dispatch);
        continue;
      }
      if (console_.IsOpen() && (cycle_ % kConsolePollInterval) == 0) {
        console_.Poll(0, running_, stop_requested, dispatch);
        if (stop_requested || !running_) {
          continue;
        }
      }
      if (options_.lifecycle == kLifecycleDev && !in_boot_mode_ &&
          reset_remaining_ == 0 && (cycle_ % kUart0PollInterval) == 0 &&
          cccd_uart0_rx_pending()) {
        TriggerReset(true);
        std::cout << "\n[VP] UART0 upload detected -> resetting chip into bootloader.\n";
        VpConsole::PrintPrompt();
      }

      StepClock();

      if (top_.rst_ni && top_.cpu_fault_o) {
        std::cerr << "Ibex reported a fault at cycle " << cycle_ << '\n';
        result_ = 1;
        break;
      }
      if (top_.rst_ni && top_.boot_fatal_o && !boot_fatal_seen_) {
        boot_fatal_seen_ = true;
        std::cerr << "[VP] BOOT_CTRL FATAL_FAULT asserted at cycle " << cycle_ << '\n';
        if (options_.auto_run) {
          result_ = kExitBootFatal;
          break;
        }
        running_ = false;
        VpConsole::PrintPrompt();
        continue;
      }
      if (top_.rst_ni && iso_active_ && TickIso()) {
        break;
      }
      if (top_.rst_ni && nfc_active_ && TickNfc()) {
        break;
      }
      if (options_.cycles != 0 && ++cycle_ == options_.cycles) {
        break;
      }
      if (options_.cycles == 0) {
        ++cycle_;
      }
    }

    CheckIncompleteSessions();
    return result_;
  }

 private:
  void StepClock() {
    if (reset_remaining_ > 0) {
      --reset_remaining_;
    } else if (!top_.rst_ni) {
      top_.rst_ni = 1;
    }
    context_.timeInc(1);
    top_.clk_i = 1;
    top_.eval();
    context_.timeInc(1);
    top_.clk_i = 0;
    top_.eval();
  }

  void DeactivateIso() {
    iso_active_ = false;
    iso_reader_ = Iso7816Reader{};
    ResetIsoPins(top_);
  }

  void DeactivateNfc() {
    nfc_active_ = false;
    nfc_reader_ = Iso14443Reader{};
    ResetNfcPins(top_);
  }

  void ActivateNfc() {
    nfc_reader_ = Iso14443Reader{};
    ResetNfcPins(top_);
    nfc_active_ = true;
  }

  void TriggerReset(bool boot_mode) {
    in_boot_mode_ = boot_mode;
    boot_fatal_seen_ = false;
    iso_active_ = false;
    iso_reader_ = Iso7816Reader{};
    nfc_active_ = false;
    nfc_pending_ = false;
    nfc_reader_ = Iso14443Reader{};
    cccd_uart0_set_rx_enabled(boot_mode);
    top_.boot_mode_i = boot_mode ? 1 : 0;
    top_.card_clk_i = 0;
    top_.card_rst_ni = 0;
    top_.reader_drive_low_i = 0;
    top_.rf_clk_i = 0;
    top_.rf_field_i = 0;
    top_.rf_rx_i = 1;
    if (!top_.rst_ni) {
      top_.rst_ni = 1;
      top_.eval();
    }
    top_.rst_ni = 0;
    top_.eval();
    reset_remaining_ = kResetCycles;
  }

  void HandleCommand(VpConsole::Command cmd, std::string_view raw) {
    switch (cmd) {
      case VpConsole::Command::Empty:
        break;
      case VpConsole::Command::Run:
        if (!running_) {
          running_ = true;
          std::cout << "Running...\n";
        }
        break;
      case VpConsole::Command::Pause:
        running_ = false;
        std::cout << "Paused at cycle " << cycle_ << ".\n";
        break;
      case VpConsole::Command::Reset:
        TriggerReset(false);
        running_ = true;
        std::cout << "Resetting chip (normal boot)...\n";
        break;
      case VpConsole::Command::Boot:
        TriggerReset(true);
        running_ = true;
        std::cout << "Resetting chip into UART0 bootloader...\n";
        break;
      case VpConsole::Command::Iso:
        iso_reader_ = Iso7816Reader{};
        ResetIsoPins(top_);
        iso_active_ = true;
        running_ = true;
        std::cout << "Starting ISO7816 reader session...\n";
        break;
      case VpConsole::Command::Nfc:
        ActivateNfc();
        running_ = true;
        std::cout << "Starting ISO14443A reader session...\n";
        break;
      case VpConsole::Command::Status:
        std::cout << (running_ ? "RUNNING" : "PAUSED") << " cycle=" << cycle_
                  << " rst_ni=" << static_cast<int>(top_.rst_ni)
                  << " boot_mode=" << static_cast<int>(top_.boot_mode_i)
                  << " iso=" << (iso_active_ ? "ACTIVE" : "IDLE")
                  << " nfc=" << (nfc_active_ ? "ACTIVE" : "IDLE") << '\n';
        break;
      case VpConsole::Command::Help:
        VpConsole::PrintHelp();
        break;
      case VpConsole::Command::Quit:
        stop_requested = 1;
        return;
      case VpConsole::Command::Unknown:
        std::cout << "Unknown command: '" << raw << "'. Type 'h' for help.\n";
        break;
    }
    VpConsole::PrintPrompt();
  }

  bool TickIso() {
    // This fixture runs reader CLK at half the SoC clock, 3.6864 MHz.
    top_.card_clk_i = !top_.card_clk_i;
    top_.eval();
    if (!top_.card_clk_i) {
      return false;
    }
    const auto status = iso_reader_.Tick(top_);
    if (status == Iso7816Reader::Result::Running) {
      return false;
    }
    DeactivateIso();
    if (status != Iso7816Reader::Result::Passed) {
      if (options_.iso) {
        result_ = 1;
        return true;
      }
      VpConsole::PrintPrompt();
      return false;
    }
    if (nfc_pending_) {
      nfc_pending_ = false;
      ActivateNfc();
      return false;
    }
    if (iso_exit_on_done_) {
      result_ = 0;
      return true;
    }
    VpConsole::PrintPrompt();
    return false;
  }

  bool TickNfc() {
    // Tick rf_clk_i at 2 rising edges per SoC clk_i cycle (~14.7 MHz async carrier).
    for (int rf_edge = 0; rf_edge < 2 && nfc_active_; ++rf_edge) {
      top_.rf_clk_i = 1;
      top_.eval();
      const auto status = nfc_reader_.Tick(top_);
      if (status != Iso14443Reader::Result::Running) {
        DeactivateNfc();
        if (nfc_exit_on_done_) {
          result_ = status == Iso14443Reader::Result::Passed ? 0 : 1;
          return true;
        }
        VpConsole::PrintPrompt();
        return false;
      }
      top_.rf_clk_i = 0;
      top_.eval();
    }
    return false;
  }

  void CheckIncompleteSessions() {
    if (!(options_.iso || options_.nfc) || result_ != 0 || stop_requested) {
      return;
    }
    if (!iso_active_ && !nfc_active_ && !nfc_pending_) {
      return;
    }
    if (iso_active_) {
      std::cerr << "ISO7816 session incomplete\n";
    }
    if (nfc_active_ || nfc_pending_) {
      std::cerr << "ISO14443 session incomplete\n";
    }
    result_ = 1;
  }

  VerilatedContext &context_;
  Vvp_top &top_;
  const Options &options_;
  VpConsole console_;
  Iso7816Reader iso_reader_;
  Iso14443Reader nfc_reader_;

  std::uint64_t cycle_ = 0;
  std::uint64_t reset_remaining_ = kResetCycles;
  bool running_ = false;
  bool in_boot_mode_ = false;
  bool boot_fatal_seen_ = false;
  bool iso_active_ = false;
  bool nfc_pending_ = false;
  bool nfc_active_ = false;
  bool iso_exit_on_done_ = false;
  bool nfc_exit_on_done_ = false;
  int result_ = 0;
};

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
  const char *sim_args[] = {argv[0], uart0_plusarg.c_str(),
                            uart1_plusarg.c_str()};
  context.commandArgs(3, sim_args);

  Vvp_top top{&context};
  top.clk_i = 0;
  top.boot_mode_i = 0;
  top.lifecycle_i = options.lifecycle;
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
    const int rc = LoadFlashImage(options.flash);
    if (rc != 0) {
      top.final();
      return rc;
    }
  }

  VpRunner runner(context, top, options);
  const int result = runner.Run();
  top.final();
  return result;
}
