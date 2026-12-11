#include "iso7816_reader.h"

#include <iomanip>
#include <initializer_list>
#include <iostream>
#include <iterator>

#include "Vvp_top.h"

namespace {

constexpr unsigned kEtu = 372;
constexpr unsigned kCharacterClocks = 12 * kEtu;
constexpr unsigned kResetHold = 512;
constexpr unsigned kMinAtrDelay = 400;
constexpr unsigned kMaxAtrDelay = 40000;
constexpr unsigned kWorkWait = 9600 * kEtu;

struct Exchange {
  const char *label;
  std::initializer_list<std::uint8_t> send;
  std::initializer_list<std::uint8_t> expect;
};

constexpr Exchange kSession[] = {
    {"ATR", {}, {0x3b, 0x00}},
    {"READ before SELECT", {0x80, 0xca, 0, 0, 1}, {0x69, 0x85}},
    {"SELECT wrong length", {0, 0xa4, 4, 0x0c, 5}, {0x67, 0x00}},
    {"SELECT procedure byte", {0, 0xa4, 4, 0x0c, 6}, {0xa4}},
    {"SELECT AID", {0xf0, 0x43, 0x43, 0x43, 0x44, 1}, {0x90, 0x00}},
    {"READ VERSION", {0x80, 0xca, 0, 0, 1}, {0xca, 0x01, 0x90, 0x00}},
};

bool Parity(std::uint8_t value) {
  value ^= value >> 4;
  value ^= value >> 2;
  value ^= value >> 1;
  return (value & 1) != 0;
}

bool SerialLevel(std::uint8_t value, unsigned bit) {
  if (bit == 0) return false;
  if (bit < 9) return ((value >> (bit - 1)) & 1) != 0;
  if (bit == 9) return Parity(value);
  return true;
}

Iso7816Reader::Result Fail(const char *step, const char *reason) {
  std::cerr << "ISO7816 FAIL (" << step << "): " << reason << '\n';
  return Iso7816Reader::Result::Failed;
}

void PrintExchange(const Exchange &exchange, std::uint64_t atr_delay) {
  std::cout << "ISO7816 " << exchange.label << " ->";
  for (auto byte : exchange.expect) {
    std::cout << ' ' << std::hex << std::uppercase << std::setfill('0') << std::setw(2)
              << static_cast<unsigned>(byte);
  }
  std::cout << std::dec << std::setfill(' ');
  if (atr_delay != 0) {
    std::cout << " (first start bit after " << atr_delay << " reader clock cycles)";
  }
  std::cout << std::endl;
}

}  // namespace

Iso7816Reader::Result Iso7816Reader::Tick(Vvp_top &top) {
  ++cycles_;
  if (cycles_ <= kResetHold) {
    return Result::Running;
  }
  if (reset_rise_ == 0) {
    top.card_rst_ni = 1;
    reset_rise_ = cycles_;
    deadline_ = cycles_ + kMaxAtrDelay;
    std::cout << "ISO7816 reader released RST" << std::endl;
  }

  const Exchange &exchange = kSession[step_];
  if (cycles_ < start_at_) {
    return Result::Running;
  }
  const std::size_t send_length = exchange.send.size() * kCharacterClocks;
  if (sent_ticks_ < send_length) {
    const auto byte = exchange.send.begin()[sent_ticks_ / kCharacterClocks];
    const auto bit = (sent_ticks_ % kCharacterClocks) / kEtu;
    top.reader_drive_low_i = !SerialLevel(byte, bit);
    ++sent_ticks_;
    deadline_ = cycles_ + kWorkWait;
    return Result::Running;
  }
  top.reader_drive_low_i = 0;
  if (cycles_ > deadline_) {
    return Fail(exchange.label, "response timed out");
  }

  const bool level = top.contact_io_o;
  if (sample_at_ == 0) {
    if (!level) {
      if (step_ == 0 && received_ == 0) {
        atr_start_ = cycles_ - reset_rise_;
        if (atr_start_ < kMinAtrDelay) {
          return Fail(exchange.label, "ATR began too early");
        }
        // The ATR limit applies to the leading edge of the first character.
        deadline_ = cycles_ + kWorkWait;
      }
      rx_bit_ = 0;
      rx_byte_ = 0;
      sample_at_ = cycles_ + kEtu / 2;
    }
    return Result::Running;
  }
  if (cycles_ != sample_at_) {
    return Result::Running;
  }

  if (rx_bit_ == 0 && level) return Fail(exchange.label, "invalid start bit");
  if (rx_bit_ >= 1 && rx_bit_ <= 8 && level) rx_byte_ |= 1u << (rx_bit_ - 1);
  if (rx_bit_ == 9 && level != Parity(rx_byte_)) return Fail(exchange.label, "invalid parity");
  if (rx_bit_ < 10) {
    ++rx_bit_;
    sample_at_ += kEtu;
    return Result::Running;
  }
  if (!level) return Fail(exchange.label, "line stayed low after parity");
  if (rx_byte_ != exchange.expect.begin()[received_]) {
    std::cerr << "Received 0x" << std::hex << static_cast<unsigned>(rx_byte_)
              << ", expected 0x" << static_cast<unsigned>(exchange.expect.begin()[received_])
              << std::dec << '\n';
    return Fail(exchange.label, "unexpected byte");
  }

  sample_at_ = 0;
  deadline_ = cycles_ + kWorkWait;
  if (++received_ == exchange.expect.size()) {
    PrintExchange(exchange, step_ == 0 ? atr_start_ : 0);
    if (++step_ == std::size(kSession)) {
      std::cout << "ISO7816 PASS" << std::endl;
      return Result::Passed;
    }
    // The final character has been sampled at 10.5 ETU. Leave at least
    // 12 ETU between its leading edge and the next command character.
    start_at_ = cycles_ + 2 * kEtu;
    sent_ticks_ = 0;
    received_ = 0;
  }
  return Result::Running;
}
