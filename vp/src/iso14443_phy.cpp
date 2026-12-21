#include "iso14443_phy.h"

#include <cstdlib>
#include <iomanip>
#include <sstream>

#include "Vvp_top.h"

namespace {

constexpr unsigned kEtuCycles = 128;
constexpr unsigned kHalfEtuCycles = kEtuCycles / 2;
constexpr unsigned kPauseCycles = 32;
constexpr unsigned kSubcarrierMinOnes = 8;
constexpr std::int64_t kFdtTolerance = 2;
constexpr std::int64_t kMinFdtGridN = 9;
constexpr std::int64_t kFdtOffsetLastZero = 20;
constexpr std::int64_t kFdtOffsetLastOne = 84;
constexpr std::size_t kMaxRxBits = 256 * 9;

constexpr std::uint8_t kSymY = 0;  // Unmodulated carrier (no pause)
constexpr std::uint8_t kSymZ = 1;  // Pause at [0..31]
constexpr std::uint8_t kSymX = 2;  // Pause at [64..95]

}  // namespace

std::uint16_t Iso14443Phy::CrcA(const std::uint8_t *data, std::size_t len) {
  std::uint16_t crc = 0x6363u;
  for (std::size_t i = 0; i < len; ++i) {
    crc ^= data[i];
    for (unsigned bit = 0; bit < 8; ++bit) {
      if ((crc & 1u) != 0) {
        crc = static_cast<std::uint16_t>((crc >> 1) ^ 0x8408u);
      } else {
        crc = static_cast<std::uint16_t>(crc >> 1);
      }
    }
  }
  return crc;
}

bool Iso14443Phy::OddParity(std::uint8_t byte) {
  byte ^= static_cast<std::uint8_t>(byte >> 4);
  byte ^= static_cast<std::uint8_t>(byte >> 2);
  byte ^= static_cast<std::uint8_t>(byte >> 1);
  return (byte & 1u) == 0;
}

std::vector<bool> Iso14443Phy::BuildByteStreamBits(
    const std::vector<std::uint8_t> &bytes) {
  std::vector<bool> bits;
  bits.reserve(bytes.size() * 9);
  for (std::uint8_t byte : bytes) {
    for (unsigned b = 0; b < 8; ++b) {
      bits.push_back(((byte >> b) & 1u) != 0);
    }
    bits.push_back(OddParity(byte));
  }
  return bits;
}

std::string Iso14443Phy::FormatHex(const std::vector<std::uint8_t> &bytes) {
  std::ostringstream oss;
  oss << std::hex << std::uppercase << std::setfill('0');
  for (std::size_t i = 0; i < bytes.size(); ++i) {
    if (i != 0) oss << ' ';
    oss << std::setw(2) << static_cast<unsigned>(bytes[i]);
  }
  return oss.str();
}

void Iso14443Phy::SetField(Vvp_top &top, bool on) {
  top.rf_field_i = on ? 1 : 0;
  DriveIdle(top);
}

void Iso14443Phy::DriveIdle(Vvp_top &top) {
  top.rf_rx_i = 1;
  prev_rf_rx_ = true;
}

void Iso14443Phy::StartShortFrame(std::uint8_t cmd7, FdtMode fdt_mode,
                                  std::uint64_t timeout_cycles,
                                  bool expect_silence) {
  std::vector<bool> bits;
  bits.reserve(7);
  for (unsigned b = 0; b < 7; ++b) {
    bits.push_back(((cmd7 >> b) & 1u) != 0);
  }
  BeginTx(bits, fdt_mode, timeout_cycles, expect_silence);
}

void Iso14443Phy::StartByteFrame(const std::vector<std::uint8_t> &bytes,
                                 bool append_crc, bool corrupt_crc,
                                 FdtMode fdt_mode,
                                 std::uint64_t timeout_cycles,
                                 bool expect_silence) {
  std::vector<std::uint8_t> frame = bytes;
  if (append_crc) {
    const std::uint16_t crc = CrcA(bytes.data(), bytes.size());
    frame.push_back(static_cast<std::uint8_t>(crc & 0xFFu));
    std::uint8_t crc_hi = static_cast<std::uint8_t>((crc >> 8) & 0xFFu);
    if (corrupt_crc) {
      crc_hi ^= 0xFFu;
    }
    frame.push_back(crc_hi);
  }
  BeginTx(BuildByteStreamBits(frame), fdt_mode, timeout_cycles, expect_silence);
}

void Iso14443Phy::StartBitAnticollFrame(
    std::uint8_t sel, std::uint8_t nvb,
    const std::vector<std::uint8_t> &full_bytes, std::uint8_t partial_byte,
    unsigned partial_bits, std::uint64_t timeout_cycles) {
  std::vector<std::uint8_t> header;
  header.reserve(2 + full_bytes.size());
  header.push_back(sel);
  header.push_back(nvb);
  header.insert(header.end(), full_bytes.begin(), full_bytes.end());
  std::vector<bool> bits = BuildByteStreamBits(header);
  for (unsigned b = 0; b < partial_bits; ++b) {
    bits.push_back(((partial_byte >> b) & 1u) != 0);
  }
  BeginTx(bits, FdtMode::Layer3Exact, timeout_cycles, false);
}

void Iso14443Phy::BeginTx(const std::vector<bool> &bits, FdtMode fdt_mode,
                          std::uint64_t timeout_cycles, bool expect_silence) {
  tx_symbols_.clear();
  tx_symbols_.reserve(bits.size() + 3);
  // SOF: Sequence Z.
  tx_symbols_.push_back(kSymZ);
  bool prev_bit = false;
  for (bool bit : bits) {
    if (bit) {
      tx_symbols_.push_back(kSymX);
      prev_bit = true;
    } else {
      tx_symbols_.push_back(prev_bit ? kSymY : kSymZ);
      prev_bit = false;
    }
  }
  // EOF: logic 0 (Y after 1, Z after 0) followed by Sequence Y.
  tx_symbols_.push_back(prev_bit ? kSymY : kSymZ);
  tx_symbols_.push_back(kSymY);

  tx_sym_idx_ = 0;
  tx_etu_pos_ = 0;
  last_tx_bit_ = !bits.empty() && bits.back();
  fdt_mode_ = fdt_mode;
  rx_timeout_cycles_ = timeout_cycles;
  expect_silence_ = expect_silence;
  phase_ = Phase::Tx;
}

void Iso14443Phy::TickTx(Vvp_top &top, std::uint64_t cycle) {
  const std::uint8_t sym = tx_symbols_[tx_sym_idx_];
  const bool in_z_pause = (sym == kSymZ && tx_etu_pos_ < kPauseCycles);
  const bool in_x_pause =
      (sym == kSymX && tx_etu_pos_ >= kHalfEtuCycles &&
       tx_etu_pos_ < kHalfEtuCycles + kPauseCycles);
  const bool rx_level = !(in_z_pause || in_x_pause);

  // FDT is measured from the rising edge of the last PCD modulation pause.
  if (!prev_rf_rx_ && rx_level) {
    last_pause_rise_ = cycle;
  }
  prev_rf_rx_ = rx_level;
  top.rf_rx_i = rx_level ? 1 : 0;

  if (++tx_etu_pos_ != kEtuCycles) {
    return;
  }
  tx_etu_pos_ = 0;
  if (++tx_sym_idx_ == tx_symbols_.size()) {
    phase_ = Phase::RxWaitSof;
    rx_deadline_ = last_pause_rise_ + rx_timeout_cycles_;
    rx_bits_.clear();
    rx_in_sof_ = true;
    rx_etu_pos_ = 0;
    rx_h1_ones_ = 0;
    rx_h2_ones_ = 0;
  }
}

Iso14443Phy::Event Iso14443Phy::TickRx(Vvp_top &top, std::uint64_t cycle,
                                       std::string &error) {
  DriveIdle(top);
  const bool tx_high = (top.rf_tx_o != 0);

  if (phase_ == Phase::RxWaitSof) {
    if (tx_high) {
      rx_fdt_ = cycle - last_pause_rise_;
      if (expect_silence_) {
        std::ostringstream oss;
        oss << "unexpected PICC subcarrier activity while silence expected (FDT="
            << rx_fdt_ << " cycles)";
        error = oss.str();
        return Event::Error;
      }
      phase_ = Phase::RxData;
      rx_in_sof_ = true;
      rx_etu_pos_ = 1;
      rx_h1_ones_ = 1;
      rx_h2_ones_ = 0;
      return Event::Busy;
    }
    if (cycle >= rx_deadline_) {
      phase_ = Phase::Idle;
      return Event::TimedOut;
    }
    return Event::Busy;
  }

  if (tx_high) {
    if (rx_etu_pos_ < kHalfEtuCycles) {
      ++rx_h1_ones_;
    } else {
      ++rx_h2_ones_;
    }
  }
  if (++rx_etu_pos_ != kEtuCycles) {
    return Event::Busy;
  }

  const bool h1 = rx_h1_ones_ >= kSubcarrierMinOnes;
  const bool h2 = rx_h2_ones_ >= kSubcarrierMinOnes;
  rx_etu_pos_ = 0;
  rx_h1_ones_ = 0;
  rx_h2_ones_ = 0;

  if (rx_in_sof_) {
    if (!h1 || h2) {
      error = "invalid PICC Manchester SOF (expected Sequence D)";
      return Event::Error;
    }
    rx_in_sof_ = false;
    return Event::Busy;
  }

  if (h1 && !h2) {
    rx_bits_.push_back(true);   // Sequence D = logic 1
  } else if (!h1 && h2) {
    rx_bits_.push_back(false);  // Sequence E = logic 0
  } else if (!h1 && !h2) {
    phase_ = Phase::Idle;
    return Event::FrameReady;   // Sequence F = EOF
  } else {
    std::ostringstream oss;
    oss << "invalid PICC Manchester symbol (both halves modulated at bit "
        << rx_bits_.size() << ")";
    error = oss.str();
    return Event::Error;
  }

  if (rx_bits_.size() > kMaxRxBits) {
    error = "PICC frame exceeded maximum length";
    return Event::Error;
  }
  return Event::Busy;
}

Iso14443Phy::Event Iso14443Phy::Tick(Vvp_top &top, std::uint64_t cycle,
                                     std::string &error) {
  if (phase_ == Phase::Tx) {
    TickTx(top, cycle);
    return Event::Busy;
  }
  if (phase_ == Phase::RxWaitSof || phase_ == Phase::RxData) {
    return TickRx(top, cycle, error);
  }
  DriveIdle(top);
  return Event::Busy;
}

bool Iso14443Phy::VerifyFdt(std::string &error) const {
  if (fdt_mode_ == FdtMode::None) {
    return true;
  }
  const std::int64_t fdt = static_cast<std::int64_t>(rx_fdt_);
  const std::int64_t offset =
      last_tx_bit_ ? kFdtOffsetLastOne : kFdtOffsetLastZero;
  const std::int64_t min_fdt = kMinFdtGridN * kEtuCycles + offset;

  if (fdt_mode_ == FdtMode::Layer3Exact) {
    if (std::abs(fdt - min_fdt) > kFdtTolerance) {
      std::ostringstream oss;
      oss << "Layer 3 FDT mismatch: measured " << fdt << " cycles, expected "
          << min_fdt << " +/- " << kFdtTolerance
          << " (last_tx_bit=" << (last_tx_bit_ ? 1 : 0) << ")";
      error = oss.str();
      return false;
    }
    return true;
  }

  // Layer 4 grid: n*128 + offset, n >= 9.
  if (fdt < min_fdt - kFdtTolerance) {
    std::ostringstream oss;
    oss << "Layer 4 FDT too early: measured " << fdt << " cycles (min "
        << (min_fdt - kFdtTolerance) << ")";
    error = oss.str();
    return false;
  }
  const std::int64_t n = (fdt - offset + kHalfEtuCycles) / kEtuCycles;
  const std::int64_t target = n * kEtuCycles + offset;
  if (n < kMinFdtGridN || std::abs(fdt - target) > kFdtTolerance) {
    std::ostringstream oss;
    oss << "Layer 4 FDT off ISO grid: measured " << fdt
        << " cycles (nearest grid n=" << n << " -> " << target
        << ", offset=" << offset << ", last_tx_bit=" << (last_tx_bit_ ? 1 : 0)
        << ")";
    error = oss.str();
    return false;
  }
  return true;
}

bool Iso14443Phy::DecodeStandardFrame(bool expect_crc,
                                      std::vector<std::uint8_t> &payload,
                                      std::string &error) const {
  if (rx_bits_.empty() || (rx_bits_.size() % 9) != 0) {
    std::ostringstream oss;
    oss << "non-byte-aligned PICC frame (" << rx_bits_.size() << " bits)";
    error = oss.str();
    return false;
  }

  const std::size_t num_bytes = rx_bits_.size() / 9;
  std::vector<std::uint8_t> raw(num_bytes, 0);
  for (std::size_t i = 0; i < num_bytes; ++i) {
    std::uint8_t value = 0;
    for (unsigned b = 0; b < 8; ++b) {
      if (rx_bits_[i * 9 + b]) {
        value = static_cast<std::uint8_t>(value | (1u << b));
      }
    }
    if (rx_bits_[i * 9 + 8] != OddParity(value)) {
      std::ostringstream oss;
      oss << "odd parity error at byte " << i << " (0x" << std::hex
          << std::uppercase << std::setw(2) << std::setfill('0')
          << static_cast<unsigned>(value) << ")";
      error = oss.str();
      return false;
    }
    raw[i] = value;
  }

  if (!expect_crc) {
    payload = std::move(raw);
    return true;
  }
  if (raw.size() < 3) {
    error = "frame too short to contain CRC_A";
    return false;
  }
  const std::size_t payload_len = raw.size() - 2;
  const std::uint16_t expected_crc = CrcA(raw.data(), payload_len);
  const std::uint16_t actual_crc = static_cast<std::uint16_t>(
      raw[payload_len] | (static_cast<std::uint16_t>(raw[payload_len + 1]) << 8));
  if (actual_crc != expected_crc) {
    std::ostringstream oss;
    oss << "CRC_A mismatch: got 0x" << std::hex << std::uppercase
        << std::setw(4) << std::setfill('0') << actual_crc << ", expected 0x"
        << std::setw(4) << expected_crc << " (raw=" << FormatHex(raw) << ")";
    error = oss.str();
    return false;
  }
  payload.assign(raw.begin(),
                 raw.begin() + static_cast<std::ptrdiff_t>(payload_len));
  return true;
}
