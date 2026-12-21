#include "vp_console.h"

#include <cctype>
#include <cerrno>
#include <fcntl.h>
#include <iostream>
#include <poll.h>
#include <sys/stat.h>
#include <unistd.h>

namespace {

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

}  // namespace

VpConsole::VpConsole() {
  fd_ = OpenConsoleFd(owned_);
  tried_tty_fallback_ = owned_ || (isatty(fd_) != 0);
}

VpConsole::~VpConsole() {
  if (owned_ && fd_ >= 0) {
    close(fd_);
  }
}

void VpConsole::ResetFd(int new_fd, bool new_owned) {
  if (owned_ && fd_ >= 0) {
    close(fd_);
  }
  fd_ = new_fd;
  owned_ = new_owned;
}

void VpConsole::PrintPrompt() { std::cout << "vp:>> " << std::flush; }

void VpConsole::PrintHelp() {
  std::cout
      << "Commands:\n"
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

std::string VpConsole::NormalizeCommand(std::string_view raw) {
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

VpConsole::Command VpConsole::ParseCommand(std::string_view normalized) {
  if (normalized.empty()) return Command::Empty;
  if (normalized == "r" || normalized == "run") return Command::Run;
  if (normalized == "p" || normalized == "pause") return Command::Pause;
  if (normalized == "reset") return Command::Reset;
  if (normalized == "boot") return Command::Boot;
  if (normalized == "iso") return Command::Iso;
  if (normalized == "nfc") return Command::Nfc;
  if (normalized == "s" || normalized == "status") return Command::Status;
  if (normalized == "h" || normalized == "help") return Command::Help;
  if (normalized == "q" || normalized == "quit") return Command::Quit;
  return Command::Unknown;
}

void VpConsole::DispatchLine(std::string_view raw_line,
                             const CommandHandler &on_command) {
  const std::string normalized = NormalizeCommand(raw_line);
  on_command(ParseCommand(normalized), normalized);
}

void VpConsole::HandleEof(const bool &running,
                          volatile std::sig_atomic_t &stop_requested,
                          const CommandHandler &on_command) {
  if (!stop_requested && !line_buf_.empty()) {
    const std::string tail = std::move(line_buf_);
    line_buf_.clear();
    DispatchLine(tail, on_command);
  }
  if (!running && !stop_requested && !saw_any_input_ && !tried_tty_fallback_) {
    tried_tty_fallback_ = true;
    const int tty_fd = TryOpenControllingTty();
    if (tty_fd >= 0) {
      ResetFd(tty_fd, true);
      return;
    }
  }
  open_ = false;
  if (!running && !stop_requested) {
    std::cout << '\n';
    stop_requested = 1;
  }
}

void VpConsole::Poll(int timeout_ms, const bool &running,
                     volatile std::sig_atomic_t &stop_requested,
                     const CommandHandler &on_command) {
  if (!open_ || stop_requested) {
    return;
  }

  pollfd pfd{};
  pfd.fd = fd_;
  pfd.events = POLLIN;
  const int ready = poll(&pfd, 1, timeout_ms);
  if (ready < 0) {
    if (errno == EINTR) {
      return;
    }
    open_ = false;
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
      n = read(fd_, buf, sizeof(buf));
    } while (n < 0 && errno == EINTR && !stop_requested);

    if (n > 0) {
      saw_any_input_ = true;
      line_buf_.append(buf, static_cast<std::size_t>(n));
      std::size_t nl = 0;
      while (!stop_requested && (nl = line_buf_.find('\n')) != std::string::npos) {
        const std::string line = line_buf_.substr(0, nl);
        line_buf_.erase(0, nl + 1);
        DispatchLine(line, on_command);
      }
    } else if (n == 0 || errno != EINTR) {
      saw_eof = true;
    }
  } else if ((pfd.revents & (POLLHUP | POLLERR | POLLNVAL)) != 0) {
    saw_eof = true;
  }

  if (saw_eof) {
    HandleEof(running, stop_requested, on_command);
  }
}
