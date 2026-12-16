#include <charconv>
#include <csignal>
#include <cstdint>
#include <iostream>
#include <string>
#include <string_view>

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
};

void PrintUsage(std::ostream &out) {
  out << "Usage: cccd-vp [--flash FW.bin] [--uart-log FILE] [--cycles COUNT]\n";
}

bool ParseOptions(int argc, char **argv, Options &options) {
  for (int i = 1; i < argc; ++i) {
    const std::string_view option = argv[i];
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
  int result = 0;
#ifdef CCCD_ISO7816_READER
  Iso7816Reader reader;
  auto reader_result = Iso7816Reader::Result::Running;
#endif
  for (std::uint64_t cycle = 0; !stop_requested && !context.gotFinish(); ++cycle) {
    if (cycle == reset_cycles) {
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
    if (options.cycles != 0 && cycle + 1 == options.cycles) {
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
