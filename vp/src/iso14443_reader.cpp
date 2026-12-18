#include "iso14443_reader.h"

#include <cmath>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <sstream>

#include "Vvp_top.h"

namespace {

constexpr unsigned kEtuCycles = 128;
constexpr unsigned kPauseCycles = 32;
constexpr unsigned kSubcarrierMinOnes = 8;
constexpr std::int64_t kFdtTolerance = 2;
constexpr std::size_t kMaxRxBits = 256 * 9;

constexpr std::uint8_t kSymY = 0;  // Unmodulated carrier (no pause)
constexpr std::uint8_t kSymZ = 1;  // Pause at [0..31]
constexpr std::uint8_t kSymX = 2;  // Pause at [64..95]

constexpr std::uint64_t kFieldOnGuardCycles = 2048;
constexpr std::uint64_t kInterFrameCycles = 2048;
constexpr std::uint64_t kLayer3TimeoutCycles = 4000;
constexpr std::uint64_t kReqaPollTimeoutCycles = 4096;
// Allow up to ~14.8M SoC cycles for ECDSA-P256 Secure Boot + CSRNG init.
constexpr unsigned kMaxReqaPolls = 4000;
constexpr std::uint64_t kSilenceCrcCycles = 20000;
constexpr std::uint64_t kSilenceHaltCycles = 12000;
constexpr std::uint64_t kLayer4TimeoutCycles = 1000000;

constexpr std::uint8_t kCmdReqa = 0x26;
constexpr std::uint8_t kCmdWupa = 0x52;

std::string FormatHex(const std::vector<std::uint8_t> &bytes) {
  std::ostringstream oss;
  oss << std::hex << std::uppercase << std::setfill('0');
  for (std::size_t i = 0; i < bytes.size(); ++i) {
    if (i != 0) oss << ' ';
    oss << std::setw(2) << static_cast<unsigned>(bytes[i]);
  }
  return oss.str();
}

std::size_t FsciToBytes(std::uint8_t fsci) {
  static constexpr std::size_t kTable[] = {16, 24, 32, 40, 48, 64, 96, 128, 256};
  return fsci < 9 ? kTable[fsci] : 256;
}

std::vector<bool> BuildByteStreamBits(const std::vector<std::uint8_t> &bytes) {
  std::vector<bool> bits;
  bits.reserve(bytes.size() * 9);
  for (std::uint8_t byte : bytes) {
    for (unsigned b = 0; b < 8; ++b) {
      bits.push_back(((byte >> b) & 1u) != 0);
    }
    bits.push_back(Iso14443Reader::OddParity(byte));
  }
  return bits;
}

const char *StepName(int step_id) {
  static constexpr const char *kNames[] = {
      "FIELD_ON",
      "REQA",
      "ANTICOLL_CL1_PARTIAL",
      "ANTICOLL_CL1_FULL",
      "SELECT_CL1",
      "RATS",
      "PPS",
      "SELECT_AID",
      "CRC_ERROR_SILENCE",
      "GET_VERSION",
      "GET_VERSION_NAK_RETRY",
      "GET_CHALLENGE",
      "ECHO_CHAIN_TX",
      "ECHO_CHAIN_RX",
      "WTX_TEST",
      "WTX_REPLY",
      "SWITCH_UID7",
      "DESELECT",
      "HALT_REQA_SILENCE",
      "WUPA_UID7",
      "ANTICOLL_UID7_CL1",
      "SELECT_UID7_CL1",
      "ANTICOLL_UID7_CL2",
      "SELECT_UID7_CL2",
      "HLTA_SILENCE",
      "HLTA_REQA_SILENCE",
      "DONE",
  };
  if (step_id >= 0 && static_cast<std::size_t>(step_id) < sizeof(kNames) / sizeof(kNames[0])) {
    return kNames[step_id];
  }
  return "UNKNOWN";
}

}  // namespace

std::uint16_t Iso14443Reader::CrcA(const std::uint8_t *data, std::size_t len) {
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

bool Iso14443Reader::OddParity(std::uint8_t byte) {
  byte ^= static_cast<std::uint8_t>(byte >> 4);
  byte ^= static_cast<std::uint8_t>(byte >> 2);
  byte ^= static_cast<std::uint8_t>(byte >> 1);
  return (byte & 1u) == 0;
}

void Iso14443Reader::StartShortFrame(std::uint8_t cmd7, FdtMode fdt_mode,
                                     std::uint64_t timeout_cycles,
                                     bool expect_silence) {
  std::vector<bool> bits;
  bits.reserve(7);
  for (unsigned b = 0; b < 7; ++b) {
    bits.push_back(((cmd7 >> b) & 1u) != 0);
  }
  BeginTx(bits, fdt_mode, timeout_cycles, expect_silence);
}

void Iso14443Reader::StartByteFrame(const std::vector<std::uint8_t> &bytes,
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

void Iso14443Reader::StartBitAnticollFrame(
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

void Iso14443Reader::BeginTx(const std::vector<bool> &bits, FdtMode fdt_mode,
                             std::uint64_t timeout_cycles,
                             bool expect_silence) {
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
  phase_ = PhyPhase::Tx;
}

void Iso14443Reader::TickTx(Vvp_top &top) {
  const std::uint8_t sym = tx_symbols_[tx_sym_idx_];
  bool rx_level = true;
  if (sym == kSymZ && tx_etu_pos_ < kPauseCycles) {
    rx_level = false;
  } else if (sym == kSymX && tx_etu_pos_ >= 64 &&
             tx_etu_pos_ < 64 + kPauseCycles) {
    rx_level = false;
  }
  if (!prev_rf_rx_ && rx_level) {
    last_pause_rise_ = cycles_;
  }
  prev_rf_rx_ = rx_level;
  top.rf_rx_i = rx_level ? 1 : 0;

  if (++tx_etu_pos_ == kEtuCycles) {
    tx_etu_pos_ = 0;
    if (++tx_sym_idx_ == tx_symbols_.size()) {
      phase_ = PhyPhase::RxWaitSof;
      rx_deadline_ = last_pause_rise_ + rx_timeout_cycles_;
      rx_bits_.clear();
      rx_in_sof_ = true;
      rx_etu_pos_ = 0;
      rx_h1_ones_ = 0;
      rx_h2_ones_ = 0;
    }
  }
}

bool Iso14443Reader::TickRx(Vvp_top &top, bool &frame_complete, bool &timed_out,
                            std::string &error) {
  frame_complete = false;
  timed_out = false;
  top.rf_rx_i = 1;
  prev_rf_rx_ = true;

  const bool tx_high = (top.rf_tx_o != 0);

  if (phase_ == PhyPhase::RxWaitSof) {
    if (tx_high) {
      rx_fdt_ = cycles_ - last_pause_rise_;
      if (expect_silence_) {
        std::ostringstream oss;
        oss << "unexpected PICC subcarrier activity while silence expected (FDT="
            << rx_fdt_ << " cycles)";
        error = oss.str();
        return false;
      }
      phase_ = PhyPhase::RxData;
      rx_in_sof_ = true;
      rx_etu_pos_ = 1;
      rx_h1_ones_ = 1;
      rx_h2_ones_ = 0;
      return true;
    }
    if (cycles_ >= rx_deadline_) {
      timed_out = true;
      phase_ = PhyPhase::Idle;
    }
    return true;
  }

  // phase_ == PhyPhase::RxData
  if (tx_high) {
    if (rx_etu_pos_ < 64) {
      ++rx_h1_ones_;
    } else {
      ++rx_h2_ones_;
    }
  }

  if (++rx_etu_pos_ == kEtuCycles) {
    const bool h1 = rx_h1_ones_ >= kSubcarrierMinOnes;
    const bool h2 = rx_h2_ones_ >= kSubcarrierMinOnes;
    rx_etu_pos_ = 0;
    rx_h1_ones_ = 0;
    rx_h2_ones_ = 0;

    if (rx_in_sof_) {
      if (!h1 || h2) {
        error = "invalid PICC Manchester SOF (expected Sequence D)";
        return false;
      }
      rx_in_sof_ = false;
      return true;
    }

    if (h1 && !h2) {
      rx_bits_.push_back(true);   // Sequence D = logic 1
    } else if (!h1 && h2) {
      rx_bits_.push_back(false);  // Sequence E = logic 0
    } else if (!h1 && !h2) {
      frame_complete = true;      // Sequence F = EOF
      phase_ = PhyPhase::Idle;
      return true;
    } else {
      std::ostringstream oss;
      oss << "invalid PICC Manchester symbol (both halves modulated at bit "
          << rx_bits_.size() << ")";
      error = oss.str();
      return false;
    }

    if (rx_bits_.size() > kMaxRxBits) {
      error = "PICC frame exceeded maximum length";
      return false;
    }
  }
  return true;
}

bool Iso14443Reader::VerifyFdt(std::string &error) const {
  if (fdt_mode_ == FdtMode::None) {
    return true;
  }
  const std::int64_t fdt = static_cast<std::int64_t>(rx_fdt_);
  const std::int64_t offset = last_tx_bit_ ? 84 : 20;
  if (fdt_mode_ == FdtMode::Layer3Exact) {
    const std::int64_t expected = 9 * 128 + offset;
    if (std::abs(fdt - expected) > kFdtTolerance) {
      std::ostringstream oss;
      oss << "Layer 3 FDT mismatch: measured " << fdt << " cycles, expected "
          << expected << " +/- " << kFdtTolerance
          << " (last_tx_bit=" << (last_tx_bit_ ? 1 : 0) << ")";
      error = oss.str();
      return false;
    }
    return true;
  }
  // Layer 4 grid: n*128 + offset, n >= 9.
  if (fdt < 9 * 128 + offset - kFdtTolerance) {
    std::ostringstream oss;
    oss << "Layer 4 FDT too early: measured " << fdt << " cycles (min "
        << (9 * 128 + offset - kFdtTolerance) << ")";
    error = oss.str();
    return false;
  }
  const std::int64_t diff = fdt - offset;
  const std::int64_t n = (diff + 64) / 128;
  const std::int64_t target = n * 128 + offset;
  if (n < 9 || std::abs(fdt - target) > kFdtTolerance) {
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

bool Iso14443Reader::DecodeStandardFrame(bool expect_crc,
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
    const bool parity = rx_bits_[i * 9 + 8];
    if (parity != OddParity(value)) {
      std::ostringstream oss;
      oss << "odd parity error at byte " << i << " (0x" << std::hex
          << std::uppercase << std::setw(2) << std::setfill('0')
          << static_cast<unsigned>(value) << ")";
      error = oss.str();
      return false;
    }
    raw[i] = value;
  }
  if (expect_crc) {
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
          << std::setw(4) << std::setfill('0') << actual_crc
          << ", expected 0x" << std::setw(4) << expected_crc
          << " (raw=" << FormatHex(raw) << ")";
      error = oss.str();
      return false;
    }
    payload.assign(raw.begin(), raw.begin() + static_cast<std::ptrdiff_t>(payload_len));
  } else {
    payload = std::move(raw);
  }
  return true;
}

Iso14443Reader::Result Iso14443Reader::Fail(const char *step,
                                            const std::string &reason) {
  std::cerr << "ISO14443 FAIL (" << step << "): " << reason << '\n';
  return Result::Failed;
}

void Iso14443Reader::ScheduleNext(Step next_step, std::uint64_t delay_cycles) {
  step_ = next_step;
  phase_ = PhyPhase::Idle;
  wait_until_ = cycles_ + delay_cycles;
}

Iso14443Reader::Result Iso14443Reader::AdvanceStep(Vvp_top &top) {
  switch (step_) {
    case Step::FieldOn:
      top.rf_field_i = 1;
      top.rf_rx_i = 1;
      prev_rf_rx_ = true;
      std::cout << "ISO14443 RF field ON" << std::endl;
      ScheduleNext(Step::ReqaPoll, kFieldOnGuardCycles);
      return Result::Running;

    case Step::ReqaPoll:
      StartShortFrame(kCmdReqa, FdtMode::Layer3Exact, kReqaPollTimeoutCycles);
      return Result::Running;

    case Step::AnticollPartial:
      // SEL=0x93, NVB=0x25: 5 LSBs of UID[0]=0x43 (0b00011).
      StartBitAnticollFrame(0x93, 0x25, {}, 0x43, 5, kLayer3TimeoutCycles);
      return Result::Running;

    case Step::AnticollFull:
      StartByteFrame({0x93, 0x20}, /*append_crc=*/false, /*corrupt_crc=*/false,
                     FdtMode::Layer3Exact, kLayer3TimeoutCycles);
      return Result::Running;

    case Step::SelectCl1:
      StartByteFrame({0x93, 0x70, 0x43, 0x43, 0x43, 0x44, 0x07},
                     /*append_crc=*/true, /*corrupt_crc=*/false,
                     FdtMode::Layer3Exact, kLayer3TimeoutCycles);
      return Result::Running;

    case Step::Rats:
      StartByteFrame({0xE0, 0x50}, /*append_crc=*/true, /*corrupt_crc=*/false,
                     FdtMode::Layer4Grid, kLayer4TimeoutCycles);
      return Result::Running;

    case Step::Pps:
      StartByteFrame({0xD0, 0x11, 0x00}, /*append_crc=*/true,
                     /*corrupt_crc=*/false, FdtMode::Layer4Grid,
                     kLayer4TimeoutCycles);
      return Result::Running;

    case Step::SelectAid:
      StartByteFrame({static_cast<std::uint8_t>(0x02u | block_num_), 0x00, 0xA4,
                      0x04, 0x0C, 0x06, 0xF0, 0x43, 0x43, 0x43, 0x44, 0x01},
                     /*append_crc=*/true, /*corrupt_crc=*/false,
                     FdtMode::Layer4Grid, kLayer4TimeoutCycles);
      return Result::Running;

    case Step::CrcErrorSilence:
      // Send an I-block with intentionally corrupted CRC_A; PICC must stay silent.
      StartByteFrame({static_cast<std::uint8_t>(0x02u | block_num_), 0x80, 0xCA,
                      0x00, 0x00, 0x01},
                     /*append_crc=*/true, /*corrupt_crc=*/true,
                     FdtMode::None, kSilenceCrcCycles,
                     /*expect_silence=*/true);
      return Result::Running;

    case Step::GetVersion:
      StartByteFrame({static_cast<std::uint8_t>(0x02u | block_num_), 0x80, 0xCA,
                      0x00, 0x00, 0x01},
                     /*append_crc=*/true, /*corrupt_crc=*/false,
                     FdtMode::Layer4Grid, kLayer4TimeoutCycles);
      return Result::Running;

    case Step::GetVersionNakRetry:
      // Send R(NAK) for current block_num_ -> PICC must retransmit last I-block.
      StartByteFrame({static_cast<std::uint8_t>(0xB2u | block_num_)},
                     /*append_crc=*/true, /*corrupt_crc=*/false,
                     FdtMode::Layer4Grid, kLayer4TimeoutCycles);
      return Result::Running;

    case Step::GetChallenge:
      StartByteFrame({static_cast<std::uint8_t>(0x02u | block_num_), 0x00, 0x84,
                      0x00, 0x00, 0x10},
                     /*append_crc=*/true, /*corrupt_crc=*/false,
                     FdtMode::Layer4Grid, kLayer4TimeoutCycles);
      return Result::Running;

    case Step::EchoChainTx: {
      if (chain_tx_apdu_.empty()) {
        chain_pattern_.resize(64);
        for (std::size_t i = 0; i < 64; ++i) {
          chain_pattern_[i] = static_cast<std::uint8_t>((i * 7u + 0xA1u) & 0xFFu);
        }
        chain_tx_apdu_.reserve(70);
        chain_tx_apdu_.insert(chain_tx_apdu_.end(),
                              {0x80, 0xE0, 0x00, 0x00, 0x40});
        chain_tx_apdu_.insert(chain_tx_apdu_.end(), chain_pattern_.begin(),
                              chain_pattern_.end());
        chain_tx_apdu_.push_back(0x40);
        chain_tx_offset_ = 0;
        chain_tx_blocks_ = 0;
        chain_rx_apdu_.clear();
        chain_rx_blocks_ = 0;
      }
      const std::size_t max_inf = fsc_ > 3 ? (fsc_ - 3) : 13;
      const std::size_t remaining = chain_tx_apdu_.size() - chain_tx_offset_;
      const std::size_t chunk_len = remaining > max_inf ? max_inf : remaining;
      const bool chaining = (chain_tx_offset_ + chunk_len) < chain_tx_apdu_.size();
      std::vector<std::uint8_t> frame;
      frame.reserve(1 + chunk_len);
      frame.push_back(static_cast<std::uint8_t>(
          0x02u | (chaining ? 0x10u : 0x00u) | block_num_));
      frame.insert(
          frame.end(),
          chain_tx_apdu_.begin() + static_cast<std::ptrdiff_t>(chain_tx_offset_),
          chain_tx_apdu_.begin() +
              static_cast<std::ptrdiff_t>(chain_tx_offset_ + chunk_len));
      chain_tx_offset_ += chunk_len;
      ++chain_tx_blocks_;
      StartByteFrame(frame, /*append_crc=*/true, /*corrupt_crc=*/false,
                     FdtMode::Layer4Grid, kLayer4TimeoutCycles);
      return Result::Running;
    }

    case Step::EchoChainRxAck:
      StartByteFrame({static_cast<std::uint8_t>(0xA2u | block_num_)},
                     /*append_crc=*/true, /*corrupt_crc=*/false,
                     FdtMode::Layer4Grid, kLayer4TimeoutCycles);
      return Result::Running;

    case Step::WtxTest:
      wtx_count_ = 0;
      StartByteFrame({static_cast<std::uint8_t>(0x02u | block_num_), 0x80, 0xF0,
                      0x00, 0x00, 0x02},
                     /*append_crc=*/true, /*corrupt_crc=*/false,
                     FdtMode::Layer4Grid, kLayer4TimeoutCycles);
      return Result::Running;

    case Step::WtxReply:
      StartByteFrame({0xF2, wtx_wtxm_}, /*append_crc=*/true,
                     /*corrupt_crc=*/false, FdtMode::Layer4Grid,
                     kLayer4TimeoutCycles);
      return Result::Running;

    case Step::SwitchUid7:
      StartByteFrame({static_cast<std::uint8_t>(0x02u | block_num_), 0x80, 0xF2,
                      0x00, 0x01},
                     /*append_crc=*/true, /*corrupt_crc=*/false,
                     FdtMode::Layer4Grid, kLayer4TimeoutCycles);
      return Result::Running;

    case Step::Deselect:
      StartByteFrame({0xC2}, /*append_crc=*/true, /*corrupt_crc=*/false,
                     FdtMode::Layer4Grid, kLayer4TimeoutCycles);
      return Result::Running;

    case Step::HaltReqaSilence:
      StartShortFrame(kCmdReqa, FdtMode::None, kSilenceHaltCycles,
                      /*expect_silence=*/true);
      return Result::Running;

    case Step::WupaUid7:
      StartShortFrame(kCmdWupa, FdtMode::Layer3Exact, kLayer3TimeoutCycles);
      return Result::Running;

    case Step::Anticoll7Cl1:
      StartByteFrame({0x93, 0x20}, /*append_crc=*/false, /*corrupt_crc=*/false,
                     FdtMode::Layer3Exact, kLayer3TimeoutCycles);
      return Result::Running;

    case Step::Select7Cl1:
      StartByteFrame({0x93, 0x70, 0x88, 0x04, 0x11, 0x22, 0xBF},
                     /*append_crc=*/true, /*corrupt_crc=*/false,
                     FdtMode::Layer3Exact, kLayer3TimeoutCycles);
      return Result::Running;

    case Step::Anticoll7Cl2:
      StartByteFrame({0x95, 0x20}, /*append_crc=*/false, /*corrupt_crc=*/false,
                     FdtMode::Layer3Exact, kLayer3TimeoutCycles);
      return Result::Running;

    case Step::Select7Cl2:
      StartByteFrame({0x95, 0x70, 0x33, 0x44, 0x55, 0x66, 0x44},
                     /*append_crc=*/true, /*corrupt_crc=*/false,
                     FdtMode::Layer3Exact, kLayer3TimeoutCycles);
      return Result::Running;

    case Step::HltaSilence:
      StartByteFrame({0x50, 0x00}, /*append_crc=*/true, /*corrupt_crc=*/false,
                     FdtMode::None, kSilenceHaltCycles,
                     /*expect_silence=*/true);
      return Result::Running;

    case Step::HltaReqaSilence:
      StartShortFrame(kCmdReqa, FdtMode::None, kSilenceHaltCycles,
                      /*expect_silence=*/true);
      return Result::Running;

    case Step::Done:
      top.rf_field_i = 0;
      top.rf_rx_i = 1;
      std::cout << "ISO14443 PASS" << std::endl;
      return Result::Passed;
  }
  return Fail("INTERNAL", "invalid state");
}

Iso14443Reader::Result Iso14443Reader::HandleEchoChainRxBlock(
    const std::vector<std::uint8_t> &payload) {
  const char *name = StepName(static_cast<int>(step_));
  if (payload.empty()) {
    return Fail(name, "empty I-block payload");
  }
  const std::uint8_t pcb = payload[0];
  const std::uint8_t expected_pcb_no_chain =
      static_cast<std::uint8_t>(0x02u | block_num_);
  if ((pcb & 0xEFu) != expected_pcb_no_chain) {
    std::ostringstream oss;
    oss << "unexpected I-block PCB 0x" << std::hex << std::uppercase
        << std::setw(2) << std::setfill('0') << static_cast<unsigned>(pcb)
        << ", expected 0x" << std::setw(2)
        << static_cast<unsigned>(expected_pcb_no_chain) << " (or chained)";
    return Fail(name, oss.str());
  }
  chain_rx_apdu_.insert(chain_rx_apdu_.end(), payload.begin() + 1,
                        payload.end());
  ++chain_rx_blocks_;
  block_num_ ^= 1u;

  if ((pcb & 0x10u) != 0) {
    if (chain_rx_blocks_ > 16) {
      return Fail(name, "too many chained PICC I-blocks");
    }
    ScheduleNext(Step::EchoChainRxAck, kInterFrameCycles);
    return Result::Running;
  }

  if (chain_tx_blocks_ < 3 || chain_rx_blocks_ < 3) {
    std::ostringstream oss;
    oss << "expected >=3 chained blocks in both directions, got TX="
        << chain_tx_blocks_ << " RX=" << chain_rx_blocks_;
    return Fail(name, oss.str());
  }
  std::vector<std::uint8_t> expected_rapdu = chain_pattern_;
  expected_rapdu.push_back(0x90);
  expected_rapdu.push_back(0x00);
  if (chain_rx_apdu_ != expected_rapdu) {
    std::ostringstream oss;
    oss << "echoed R-APDU mismatch (len=" << chain_rx_apdu_.size()
        << ", expected " << expected_rapdu.size() << ")";
    return Fail(name, oss.str());
  }
  std::cout << "ISO14443 ECHO_CHAIN -> 64 bytes echoed + 90 00 (TX "
            << chain_tx_blocks_ << " blocks, RX " << chain_rx_blocks_
            << " blocks, last FDT=" << rx_fdt_ << " cycles)" << std::endl;
  ScheduleNext(Step::WtxTest, kInterFrameCycles);
  return Result::Running;
}

Iso14443Reader::Result Iso14443Reader::HandleWtxOrReply(
    const std::vector<std::uint8_t> &payload) {
  const char *name = StepName(static_cast<int>(step_));
  if (payload.size() == 2 && payload[0] == 0xF2u) {
    const std::uint8_t wtxm = static_cast<std::uint8_t>(payload[1] & 0x3Fu);
    if (wtxm < 1 || wtxm > 59) {
      return Fail(name, "S(WTX) WTXM out of range (1..59)");
    }
    if (++wtx_count_ > 8) {
      return Fail(name, "excessive S(WTX) requests");
    }
    wtx_wtxm_ = wtxm;
    std::cout << "ISO14443 S(WTX) #" << wtx_count_
              << " received (WTXM=" << static_cast<unsigned>(wtxm)
              << ", FDT=" << rx_fdt_ << " cycles)" << std::endl;
    ScheduleNext(Step::WtxReply, kInterFrameCycles);
    return Result::Running;
  }

  if (wtx_count_ == 0) {
    return Fail(name, "expected at least one S(WTX) before final I-block");
  }
  const std::vector<std::uint8_t> expected = {
      static_cast<std::uint8_t>(0x02u | block_num_), 0x4F, 0x4B, 0x90, 0x00};
  if (payload != expected) {
    return Fail(name, "unexpected WTX_TEST reply: " + FormatHex(payload));
  }
  block_num_ ^= 1u;
  std::cout << "ISO14443 WTX_TEST -> 4F 4B 90 00 (after " << wtx_count_
            << " S(WTX), FDT=" << rx_fdt_ << " cycles)" << std::endl;
  ScheduleNext(Step::SwitchUid7, kInterFrameCycles);
  return Result::Running;
}

Iso14443Reader::Result Iso14443Reader::HandleResponse(Vvp_top &top,
                                                      bool timed_out) {
  const char *name = StepName(static_cast<int>(step_));

  // Handle silence-expected steps cleanly.
  if (expect_silence_) {
    if (!timed_out) {
      return Fail(name, "unexpected PICC response while silence expected");
    }
    switch (step_) {
      case Step::CrcErrorSilence:
        std::cout << "ISO14443 CRC_ERROR -> PICC stayed silent as required"
                  << std::endl;
        ScheduleNext(Step::GetVersion, kInterFrameCycles);
        return Result::Running;
      case Step::HaltReqaSilence:
        std::cout << "ISO14443 HALT REQA -> PICC stayed silent in HALT"
                  << std::endl;
        ScheduleNext(Step::WupaUid7, kInterFrameCycles);
        return Result::Running;
      case Step::HltaSilence:
        std::cout << "ISO14443 HLTA -> silent transition to HALT" << std::endl;
        ScheduleNext(Step::HltaReqaSilence, kInterFrameCycles);
        return Result::Running;
      case Step::HltaReqaSilence:
        std::cout << "ISO14443 HLTA REQA -> PICC stayed silent in HALT"
                  << std::endl;
        top.rf_field_i = 0;
        top.rf_rx_i = 1;
        ScheduleNext(Step::Done, 0);
        return Result::Running;
      default:
        return Fail(name, "unexpected silence state");
    }
  }

  // Handle REQA polling retries while firmware finishes booting / CSRNG init.
  if (timed_out) {
    if (step_ == Step::ReqaPoll && reqa_polls_ < kMaxReqaPolls) {
      ++reqa_polls_;
      ScheduleNext(Step::ReqaPoll, kInterFrameCycles);
      return Result::Running;
    }
    return Fail(name, "response timed out");
  }

  std::string error;
  if (!VerifyFdt(error)) {
    return Fail(name, error);
  }

  // Bit-oriented partial anticollision response (NVB=0x25 -> 40 bits).
  if (step_ == Step::AnticollPartial) {
    const std::vector<std::uint8_t> cl1 = {0x43, 0x43, 0x43, 0x44, 0x07};
    const std::vector<bool> full_bits = BuildByteStreamBits(cl1);
    const std::size_t prefix_bits = 5;
    const std::size_t expected_rx_bits = full_bits.size() - prefix_bits;
    if (rx_bits_.size() != expected_rx_bits) {
      std::ostringstream oss;
      oss << "partial anticoll bit count mismatch: got " << rx_bits_.size()
          << ", expected " << expected_rx_bits;
      return Fail(name, oss.str());
    }
    for (std::size_t i = 0; i < expected_rx_bits; ++i) {
      if (rx_bits_[i] != full_bits[prefix_bits + i]) {
        std::ostringstream oss;
        oss << "partial anticoll bit mismatch at rx bit " << i << " (got "
            << (rx_bits_[i] ? 1 : 0) << ", expected "
            << (full_bits[prefix_bits + i] ? 1 : 0) << ")";
        return Fail(name, oss.str());
      }
    }
    std::cout << "ISO14443 ANTICOLL CL1 (NVB=0x25) -> 35 remaining data bits + "
                 "parity OK, UID=43 43 43 44 BCC=07 (FDT="
              << rx_fdt_ << " cycles)" << std::endl;
    ScheduleNext(Step::AnticollFull, kInterFrameCycles);
    return Result::Running;
  }

  const bool expect_crc =
      !(step_ == Step::ReqaPoll || step_ == Step::AnticollFull ||
        step_ == Step::WupaUid7 || step_ == Step::Anticoll7Cl1 ||
        step_ == Step::Anticoll7Cl2);

  std::vector<std::uint8_t> payload;
  if (!DecodeStandardFrame(expect_crc, payload, error)) {
    return Fail(name, error);
  }

  switch (step_) {
    case Step::ReqaPoll:
      if (payload != std::vector<std::uint8_t>{0x04, 0x00}) {
        return Fail(name, "unexpected ATQA: " + FormatHex(payload));
      }
      std::cout << "ISO14443 REQA -> ATQA " << FormatHex(payload)
                << " (FDT=" << rx_fdt_ << " cycles, polls=" << (reqa_polls_ + 1)
                << ")" << std::endl;
      ScheduleNext(Step::AnticollPartial, kInterFrameCycles);
      return Result::Running;

    case Step::AnticollFull:
      if (payload != std::vector<std::uint8_t>{0x43, 0x43, 0x43, 0x44, 0x07}) {
        return Fail(name, "unexpected CL1 UID+BCC: " + FormatHex(payload));
      }
      std::cout << "ISO14443 ANTICOLL CL1 (NVB=0x20) -> " << FormatHex(payload)
                << " (FDT=" << rx_fdt_ << " cycles)" << std::endl;
      ScheduleNext(Step::SelectCl1, kInterFrameCycles);
      return Result::Running;

    case Step::SelectCl1:
      if (payload != std::vector<std::uint8_t>{0x20}) {
        return Fail(name, "unexpected SAK: " + FormatHex(payload));
      }
      std::cout << "ISO14443 SELECT CL1 -> SAK " << FormatHex(payload)
                << " (FDT=" << rx_fdt_ << " cycles)" << std::endl;
      ScheduleNext(Step::Rats, kInterFrameCycles);
      return Result::Running;

    case Step::Rats: {
      if (payload.size() < 2 || payload[0] != payload.size()) {
        return Fail(name, "invalid ATS length/TL: " + FormatHex(payload));
      }
      const std::uint8_t t0 = payload[1];
      if (t0 != 0x72u) {
        return Fail(name, "unexpected ATS T0 (expected 0x72): " + FormatHex(payload));
      }
      fsc_ = FsciToBytes(static_cast<std::uint8_t>(t0 & 0x0Fu));
      std::size_t hist_off = 2;
      if ((t0 & 0x10u) != 0) ++hist_off;
      if ((t0 & 0x20u) != 0) ++hist_off;
      if ((t0 & 0x40u) != 0) ++hist_off;
      if (hist_off > payload.size()) {
        return Fail(name, "truncated ATS interface bytes: " + FormatHex(payload));
      }
      const std::vector<std::uint8_t> hist(
          payload.begin() + static_cast<std::ptrdiff_t>(hist_off),
          payload.end());
      if (hist != std::vector<std::uint8_t>{'C', 'C', 'C', 'D'}) {
        return Fail(name, "unexpected ATS historical bytes: " + FormatHex(hist));
      }
      block_num_ = 0;
      std::cout << "ISO14443 RATS -> ATS " << FormatHex(payload)
                << " (FSC=" << fsc_ << ", hist=\"CCCD\", FDT=" << rx_fdt_
                << " cycles)" << std::endl;
      ScheduleNext(Step::Pps, kInterFrameCycles);
      return Result::Running;
    }

    case Step::Pps:
      if (payload != std::vector<std::uint8_t>{0xD0}) {
        return Fail(name, "unexpected PPS reply: " + FormatHex(payload));
      }
      std::cout << "ISO14443 PPS -> " << FormatHex(payload)
                << " (FDT=" << rx_fdt_ << " cycles)" << std::endl;
      ScheduleNext(Step::SelectAid, kInterFrameCycles);
      return Result::Running;

    case Step::SelectAid: {
      const std::vector<std::uint8_t> expected = {
          static_cast<std::uint8_t>(0x02u | block_num_), 0x90, 0x00};
      if (payload != expected) {
        return Fail(name, "unexpected SELECT AID reply: " + FormatHex(payload));
      }
      block_num_ ^= 1u;
      std::cout << "ISO14443 SELECT AID -> 90 00 (FDT=" << rx_fdt_
                << " cycles)" << std::endl;
      ScheduleNext(Step::CrcErrorSilence, kInterFrameCycles);
      return Result::Running;
    }

    case Step::GetVersion: {
      const std::vector<std::uint8_t> expected = {
          static_cast<std::uint8_t>(0x02u | block_num_), 0x01, 0x90, 0x00};
      if (payload != expected) {
        return Fail(name, "unexpected GET VERSION reply: " + FormatHex(payload));
      }
      // Do NOT toggle block_num_ yet; next step tests R(NAK) retransmission.
      std::cout << "ISO14443 GET VERSION -> 01 90 00 (FDT=" << rx_fdt_
                << " cycles)" << std::endl;
      ScheduleNext(Step::GetVersionNakRetry, kInterFrameCycles);
      return Result::Running;
    }

    case Step::GetVersionNakRetry: {
      const std::vector<std::uint8_t> expected = {
          static_cast<std::uint8_t>(0x02u | block_num_), 0x01, 0x90, 0x00};
      if (payload != expected) {
        return Fail(name, "unexpected R(NAK) retransmit: " + FormatHex(payload));
      }
      block_num_ ^= 1u;
      std::cout << "ISO14443 R(NAK) retry -> 01 90 00 retransmitted identically"
                << " (FDT=" << rx_fdt_ << " cycles)" << std::endl;
      ScheduleNext(Step::GetChallenge, kInterFrameCycles);
      return Result::Running;
    }

    case Step::GetChallenge: {
      if (payload.size() != 19 ||
          payload[0] != static_cast<std::uint8_t>(0x02u | block_num_) ||
          payload[17] != 0x90u || payload[18] != 0x00u) {
        return Fail(name, "unexpected GET CHALLENGE reply: " + FormatHex(payload));
      }
      bool all_zero = true;
      for (std::size_t i = 1; i <= 16; ++i) {
        if (payload[i] != 0) all_zero = false;
      }
      if (all_zero) {
        return Fail(name, "GET CHALLENGE returned all-zero bytes");
      }
      block_num_ ^= 1u;
      std::vector<std::uint8_t> challenge(payload.begin() + 1,
                                          payload.begin() + 17);
      std::cout << "ISO14443 GET CHALLENGE -> " << FormatHex(challenge)
                << " 90 00 (FDT=" << rx_fdt_ << " cycles)" << std::endl;
      ScheduleNext(Step::EchoChainTx, kInterFrameCycles);
      return Result::Running;
    }

    case Step::EchoChainTx:
      if (chain_tx_offset_ < chain_tx_apdu_.size()) {
        const std::vector<std::uint8_t> expected_ack = {
            static_cast<std::uint8_t>(0xA2u | block_num_)};
        if (payload != expected_ack) {
          return Fail(name,
                      "expected R(ACK) for chained TX chunk, got: " +
                          FormatHex(payload));
        }
        block_num_ ^= 1u;
        ScheduleNext(Step::EchoChainTx, kInterFrameCycles);
        return Result::Running;
      }
      return HandleEchoChainRxBlock(payload);

    case Step::EchoChainRxAck:
      return HandleEchoChainRxBlock(payload);

    case Step::WtxTest:
    case Step::WtxReply:
      return HandleWtxOrReply(payload);

    case Step::SwitchUid7: {
      const std::vector<std::uint8_t> expected = {
          static_cast<std::uint8_t>(0x02u | block_num_), 0x90, 0x00};
      if (payload != expected) {
        return Fail(name, "unexpected SWITCH_UID7 reply: " + FormatHex(payload));
      }
      block_num_ ^= 1u;
      std::cout << "ISO14443 SWITCH_UID7 -> 90 00 (FDT=" << rx_fdt_
                << " cycles)" << std::endl;
      ScheduleNext(Step::Deselect, kInterFrameCycles);
      return Result::Running;
    }

    case Step::Deselect:
      if (payload != std::vector<std::uint8_t>{0xC2}) {
        return Fail(name, "unexpected S(DESELECT) reply: " + FormatHex(payload));
      }
      std::cout << "ISO14443 S(DESELECT) -> C2 (FDT=" << rx_fdt_ << " cycles)"
                << std::endl;
      ScheduleNext(Step::HaltReqaSilence, kInterFrameCycles);
      return Result::Running;

    case Step::WupaUid7:
      if (payload != std::vector<std::uint8_t>{0x44, 0x00}) {
        return Fail(name, "unexpected 7-byte UID ATQA: " + FormatHex(payload));
      }
      std::cout << "ISO14443 WUPA (7B UID) -> ATQA " << FormatHex(payload)
                << " (FDT=" << rx_fdt_ << " cycles)" << std::endl;
      ScheduleNext(Step::Anticoll7Cl1, kInterFrameCycles);
      return Result::Running;

    case Step::Anticoll7Cl1:
      if (payload != std::vector<std::uint8_t>{0x88, 0x04, 0x11, 0x22, 0xBF}) {
        return Fail(name, "unexpected 7B CL1 UID+BCC: " + FormatHex(payload));
      }
      std::cout << "ISO14443 ANTICOLL CL1 (7B) -> " << FormatHex(payload)
                << " (FDT=" << rx_fdt_ << " cycles)" << std::endl;
      ScheduleNext(Step::Select7Cl1, kInterFrameCycles);
      return Result::Running;

    case Step::Select7Cl1:
      if (payload != std::vector<std::uint8_t>{0x04}) {
        return Fail(name, "unexpected 7B CL1 SAK (expected 0x04): " +
                              FormatHex(payload));
      }
      std::cout << "ISO14443 SELECT CL1 (7B) -> SAK " << FormatHex(payload)
                << " (cascade, FDT=" << rx_fdt_ << " cycles)" << std::endl;
      ScheduleNext(Step::Anticoll7Cl2, kInterFrameCycles);
      return Result::Running;

    case Step::Anticoll7Cl2:
      if (payload != std::vector<std::uint8_t>{0x33, 0x44, 0x55, 0x66, 0x44}) {
        return Fail(name, "unexpected 7B CL2 UID+BCC: " + FormatHex(payload));
      }
      std::cout << "ISO14443 ANTICOLL CL2 (7B) -> " << FormatHex(payload)
                << " (FDT=" << rx_fdt_ << " cycles)" << std::endl;
      ScheduleNext(Step::Select7Cl2, kInterFrameCycles);
      return Result::Running;

    case Step::Select7Cl2:
      if (payload != std::vector<std::uint8_t>{0x20}) {
        return Fail(name, "unexpected 7B CL2 SAK (expected 0x20): " +
                              FormatHex(payload));
      }
      std::cout << "ISO14443 SELECT CL2 (7B) -> SAK " << FormatHex(payload)
                << " (complete, FDT=" << rx_fdt_ << " cycles)" << std::endl;
      ScheduleNext(Step::HltaSilence, kInterFrameCycles);
      return Result::Running;

    default:
      return Fail(name, "unexpected response in state");
  }
}

Iso14443Reader::Result Iso14443Reader::Tick(Vvp_top &top) {
  ++cycles_;

  if (phase_ == PhyPhase::Idle) {
    top.rf_rx_i = 1;
    prev_rf_rx_ = true;
    if (cycles_ < wait_until_) {
      return Result::Running;
    }
    const Result r = AdvanceStep(top);
    if (r != Result::Running) {
      return r;
    }
    if (phase_ == PhyPhase::Tx) {
      TickTx(top);
    }
    return Result::Running;
  }

  if (phase_ == PhyPhase::Tx) {
    TickTx(top);
    return Result::Running;
  }

  bool frame_complete = false;
  bool timed_out = false;
  std::string error;
  if (!TickRx(top, frame_complete, timed_out, error)) {
    return Fail(StepName(static_cast<int>(step_)), error);
  }
  if (frame_complete || timed_out) {
    return HandleResponse(top, timed_out);
  }
  return Result::Running;
}
