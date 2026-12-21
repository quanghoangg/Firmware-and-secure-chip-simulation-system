#ifndef CCCD_VP_VP_CONSOLE_H_
#define CCCD_VP_VP_CONSOLE_H_

#include <csignal>
#include <functional>
#include <string>
#include <string_view>

// Non-blocking interactive console for cccd-vp: manages stdin / controlling
// /dev/tty fallback, line buffering, prompt/help output, and command parsing.
class VpConsole {
 public:
  enum class Command {
    Empty,
    Run,
    Pause,
    Reset,
    Boot,
    Iso,
    Nfc,
    Status,
    Help,
    Quit,
    Unknown,
  };

  using CommandHandler = std::function<void(Command, std::string_view)>;

  VpConsole();
  ~VpConsole();

  VpConsole(const VpConsole &) = delete;
  VpConsole &operator=(const VpConsole &) = delete;

  bool IsOpen() const { return open_; }

  // Polls the console fd up to timeout_ms and dispatches any complete lines.
  // Stops early if stop_requested becomes non-zero. Sets stop_requested on
  // fatal error or EOF while paused.
  void Poll(int timeout_ms, const bool &running,
            volatile std::sig_atomic_t &stop_requested,
            const CommandHandler &on_command);

  static void PrintPrompt();
  static void PrintHelp();
  static std::string NormalizeCommand(std::string_view raw);
  static Command ParseCommand(std::string_view normalized);

 private:
  void ResetFd(int new_fd, bool new_owned);
  void DispatchLine(std::string_view raw_line,
                    const CommandHandler &on_command);
  void HandleEof(const bool &running,
                 volatile std::sig_atomic_t &stop_requested,
                 const CommandHandler &on_command);

  int fd_ = -1;
  bool owned_ = false;
  bool open_ = true;
  bool saw_any_input_ = false;
  bool tried_tty_fallback_ = false;
  std::string line_buf_;
};

#endif
