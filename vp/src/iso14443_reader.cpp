#include "iso14443_reader.h"

#include <iomanip>
#include <iostream>
#include <sstream>

#include "Vvp_top.h"

namespace {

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
constexpr std::uint8_t kCmdHlta = 0x50;
constexpr std::uint8_t kSelCl1 = 0x93;
constexpr std::uint8_t kSelCl2 = 0x95;
constexpr std::uint8_t kNvbAnticoll = 0x20;
constexpr std::uint8_t kNvbSelect = 0x70;

constexpr std::uint8_t kPcbIBlock = 0x02;
constexpr std::uint8_t kPcbChainBit = 0x10;
constexpr std::uint8_t kPcbRAck = 0xA2;
constexpr std::uint8_t kPcbRNak = 0xB2;
constexpr std::uint8_t kPcbSDeselect = 0xC2;
constexpr std::uint8_t kPcbSWtx = 0xF2;

std::size_t FsciToBytes(std::uint8_t fsci) {
  static constexpr std::size_t kTable[] = {16, 24, 32, 40, 48, 64, 96, 128, 256};
  return fsci < 9 ? kTable[fsci] : 256;
}

const char *StepName(int step_id) {
  static constexpr const char *kNames[] = {
      "FIELD_ON",            "REQA",                 "ANTICOLL_CL1_PARTIAL",
      "ANTICOLL_CL1_FULL",   "SELECT_CL1",           "RATS",
      "PPS",                 "SELECT_AID",           "CRC_ERROR_SILENCE",
      "GET_VERSION",         "GET_VERSION_NAK_RETRY","GET_CHALLENGE",
      "ECHO_CHAIN_TX",       "ECHO_CHAIN_RX",        "WTX_TEST",
      "WTX_REPLY",           "SWITCH_UID7",          "DESELECT",
      "HALT_REQA_SILENCE",   "WUPA_UID7",            "ANTICOLL_UID7_CL1",
      "SELECT_UID7_CL1",     "ANTICOLL_UID7_CL2",    "SELECT_UID7_CL2",
      "HLTA_SILENCE",        "HLTA_REQA_SILENCE",    "DONE",
  };
  if (step_id >= 0 &&
      static_cast<std::size_t>(step_id) < sizeof(kNames) / sizeof(kNames[0])) {
    return kNames[step_id];
  }
  return "UNKNOWN";
}

}  // namespace

void Iso14443Reader::SendLayer3(const std::vector<std::uint8_t> &bytes,
                                bool append_crc) {
  phy_.StartByteFrame(bytes, append_crc, /*corrupt_crc=*/false,
                      Iso14443Phy::FdtMode::Layer3Exact, kLayer3TimeoutCycles);
}

void Iso14443Reader::SendLayer4(const std::vector<std::uint8_t> &bytes) {
  phy_.StartByteFrame(bytes, /*append_crc=*/true, /*corrupt_crc=*/false,
                      Iso14443Phy::FdtMode::Layer4Grid, kLayer4TimeoutCycles);
}

void Iso14443Reader::SendIBlock(std::initializer_list<std::uint8_t> apdu,
                                bool corrupt_crc) {
  std::vector<std::uint8_t> frame;
  frame.reserve(1 + apdu.size());
  frame.push_back(static_cast<std::uint8_t>(kPcbIBlock | block_num_));
  frame.insert(frame.end(), apdu.begin(), apdu.end());
  if (corrupt_crc) {
    phy_.StartByteFrame(frame, /*append_crc=*/true, /*corrupt_crc=*/true,
                        Iso14443Phy::FdtMode::None, kSilenceCrcCycles,
                        /*expect_silence=*/true);
  } else {
    SendLayer4(frame);
  }
}

void Iso14443Reader::SendNextEchoChainBlock() {
  if (chain_tx_apdu_.empty()) {
    chain_pattern_.resize(64);
    for (std::size_t i = 0; i < 64; ++i) {
      chain_pattern_[i] = static_cast<std::uint8_t>((i * 7u + 0xA1u) & 0xFFu);
    }
    chain_tx_apdu_.reserve(70);
    chain_tx_apdu_.insert(chain_tx_apdu_.end(), {0x80, 0xE0, 0x00, 0x00, 0x40});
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
      kPcbIBlock | (chaining ? kPcbChainBit : 0x00u) | block_num_));
  frame.insert(
      frame.end(),
      chain_tx_apdu_.begin() + static_cast<std::ptrdiff_t>(chain_tx_offset_),
      chain_tx_apdu_.begin() +
          static_cast<std::ptrdiff_t>(chain_tx_offset_ + chunk_len));
  chain_tx_offset_ += chunk_len;
  ++chain_tx_blocks_;
  SendLayer4(frame);
}

Iso14443Reader::Result Iso14443Reader::Fail(const std::string &reason) const {
  std::cerr << "ISO14443 FAIL (" << StepName(static_cast<int>(step_))
            << "): " << reason << '\n';
  return Result::Failed;
}

void Iso14443Reader::ScheduleNext(Step next_step, std::uint64_t delay_cycles) {
  step_ = next_step;
  wait_until_ = cycles_ + delay_cycles;
}

Iso14443Reader::Result Iso14443Reader::ExpectExactReply(
    const std::vector<std::uint8_t> &payload,
    std::initializer_list<std::uint8_t> expected, const char *err_prefix,
    const std::string &ok_msg, Step next_step) {
  const std::vector<std::uint8_t> exp(expected);
  if (payload != exp) {
    return Fail(std::string(err_prefix) + Iso14443Phy::FormatHex(payload));
  }
  std::cout << ok_msg << std::endl;
  ScheduleNext(next_step, kInterFrameCycles);
  return Result::Running;
}

Iso14443Reader::Result Iso14443Reader::ExpectIBlockReply(
    const std::vector<std::uint8_t> &payload,
    std::initializer_list<std::uint8_t> expected_inf, bool toggle_block_num,
    const char *err_prefix, const char *ok_msg, Step next_step) {
  std::vector<std::uint8_t> exp;
  exp.reserve(1 + expected_inf.size());
  exp.push_back(static_cast<std::uint8_t>(kPcbIBlock | block_num_));
  exp.insert(exp.end(), expected_inf.begin(), expected_inf.end());
  if (payload != exp) {
    return Fail(std::string(err_prefix) + Iso14443Phy::FormatHex(payload));
  }
  if (toggle_block_num) {
    block_num_ ^= 1u;
  }
  std::cout << ok_msg << " (FDT=" << phy_.LastFdt() << " cycles)" << std::endl;
  ScheduleNext(next_step, kInterFrameCycles);
  return Result::Running;
}

Iso14443Reader::Result Iso14443Reader::AdvanceStep(Vvp_top &top) {
  switch (step_) {
    case Step::FieldOn:
      phy_.SetField(top, true);
      std::cout << "ISO14443 RF field ON" << std::endl;
      ScheduleNext(Step::ReqaPoll, kFieldOnGuardCycles);
      return Result::Running;

    case Step::ReqaPoll:
      phy_.StartShortFrame(kCmdReqa, Iso14443Phy::FdtMode::Layer3Exact,
                           kReqaPollTimeoutCycles);
      return Result::Running;

    case Step::AnticollPartial:
      // SEL=0x93, NVB=0x25: 5 LSBs of UID[0]=0x43 (0b00011).
      phy_.StartBitAnticollFrame(kSelCl1, 0x25, {}, 0x43, 5,
                                 kLayer3TimeoutCycles);
      return Result::Running;

    case Step::AnticollFull:
      SendLayer3({kSelCl1, kNvbAnticoll}, /*append_crc=*/false);
      return Result::Running;

    case Step::SelectCl1:
      SendLayer3({kSelCl1, kNvbSelect, 0x43, 0x43, 0x43, 0x44, 0x07},
                 /*append_crc=*/true);
      return Result::Running;

    case Step::Rats:
      SendLayer4({0xE0, 0x50});
      return Result::Running;

    case Step::Pps:
      SendLayer4({0xD0, 0x11, 0x00});
      return Result::Running;

    case Step::SelectAid:
      SendIBlock({0x00, 0xA4, 0x04, 0x0C, 0x06, 0xF0, 0x43, 0x43, 0x43, 0x44,
                  0x01});
      return Result::Running;

    case Step::CrcErrorSilence:
      // Intentionally corrupt CRC_A; PICC must stay silent.
      SendIBlock({0x80, 0xCA, 0x00, 0x00, 0x01}, /*corrupt_crc=*/true);
      return Result::Running;

    case Step::GetVersion:
      SendIBlock({0x80, 0xCA, 0x00, 0x00, 0x01});
      return Result::Running;

    case Step::GetVersionNakRetry:
      // R(NAK) for current block_num_ -> PICC must retransmit last I-block.
      SendLayer4({static_cast<std::uint8_t>(kPcbRNak | block_num_)});
      return Result::Running;

    case Step::GetChallenge:
      SendIBlock({0x00, 0x84, 0x00, 0x00, 0x10});
      return Result::Running;

    case Step::EchoChainTx:
      SendNextEchoChainBlock();
      return Result::Running;

    case Step::EchoChainRxAck:
      SendLayer4({static_cast<std::uint8_t>(kPcbRAck | block_num_)});
      return Result::Running;

    case Step::WtxTest:
      wtx_count_ = 0;
      SendIBlock({0x80, 0xF0, 0x00, 0x00, 0x02});
      return Result::Running;

    case Step::WtxReply:
      SendLayer4({kPcbSWtx, wtx_wtxm_});
      return Result::Running;

    case Step::SwitchUid7:
      SendIBlock({0x80, 0xF2, 0x00, 0x01});
      return Result::Running;

    case Step::Deselect:
      SendLayer4({kPcbSDeselect});
      return Result::Running;

    case Step::HaltReqaSilence:
      phy_.StartShortFrame(kCmdReqa, Iso14443Phy::FdtMode::None,
                           kSilenceHaltCycles, /*expect_silence=*/true);
      return Result::Running;

    case Step::WupaUid7:
      phy_.StartShortFrame(kCmdWupa, Iso14443Phy::FdtMode::Layer3Exact,
                           kLayer3TimeoutCycles);
      return Result::Running;

    case Step::Anticoll7Cl1:
      SendLayer3({kSelCl1, kNvbAnticoll}, /*append_crc=*/false);
      return Result::Running;

    case Step::Select7Cl1:
      SendLayer3({kSelCl1, kNvbSelect, 0x88, 0x04, 0x11, 0x22, 0xBF},
                 /*append_crc=*/true);
      return Result::Running;

    case Step::Anticoll7Cl2:
      SendLayer3({kSelCl2, kNvbAnticoll}, /*append_crc=*/false);
      return Result::Running;

    case Step::Select7Cl2:
      SendLayer3({kSelCl2, kNvbSelect, 0x33, 0x44, 0x55, 0x66, 0x44},
                 /*append_crc=*/true);
      return Result::Running;

    case Step::HltaSilence:
      phy_.StartByteFrame({kCmdHlta, 0x00}, /*append_crc=*/true,
                          /*corrupt_crc=*/false, Iso14443Phy::FdtMode::None,
                          kSilenceHaltCycles, /*expect_silence=*/true);
      return Result::Running;

    case Step::HltaReqaSilence:
      phy_.StartShortFrame(kCmdReqa, Iso14443Phy::FdtMode::None,
                           kSilenceHaltCycles, /*expect_silence=*/true);
      return Result::Running;

    case Step::Done:
      phy_.SetField(top, false);
      std::cout << "ISO14443 PASS" << std::endl;
      return Result::Passed;
  }
  return Fail("invalid state");
}

Iso14443Reader::Result Iso14443Reader::HandleSilence(Vvp_top &top) {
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
      phy_.SetField(top, false);
      ScheduleNext(Step::Done, 0);
      return Result::Running;

    default:
      return Fail("unexpected silence state");
  }
}

Iso14443Reader::Result Iso14443Reader::HandleAnticollPartial() {
  const std::vector<bool> full_bits =
      Iso14443Phy::BuildByteStreamBits({0x43, 0x43, 0x43, 0x44, 0x07});
  constexpr std::size_t kPrefixBits = 5;
  const std::size_t expected_rx_bits = full_bits.size() - kPrefixBits;
  const auto &rx_bits = phy_.RxBits();

  if (rx_bits.size() != expected_rx_bits) {
    std::ostringstream oss;
    oss << "partial anticoll bit count mismatch: got " << rx_bits.size()
        << ", expected " << expected_rx_bits;
    return Fail(oss.str());
  }
  for (std::size_t i = 0; i < expected_rx_bits; ++i) {
    if (rx_bits[i] != full_bits[kPrefixBits + i]) {
      std::ostringstream oss;
      oss << "partial anticoll bit mismatch at rx bit " << i << " (got "
          << (rx_bits[i] ? 1 : 0) << ", expected "
          << (full_bits[kPrefixBits + i] ? 1 : 0) << ")";
      return Fail(oss.str());
    }
  }
  std::cout << "ISO14443 ANTICOLL CL1 (NVB=0x25) -> 35 remaining data bits + "
               "parity OK, UID=43 43 43 44 BCC=07 (FDT="
            << phy_.LastFdt() << " cycles)" << std::endl;
  ScheduleNext(Step::AnticollFull, kInterFrameCycles);
  return Result::Running;
}

Iso14443Reader::Result Iso14443Reader::HandleRats(
    const std::vector<std::uint8_t> &payload) {
  if (payload.size() < 2 || payload[0] != payload.size()) {
    return Fail("invalid ATS length/TL: " + Iso14443Phy::FormatHex(payload));
  }
  const std::uint8_t t0 = payload[1];
  if (t0 != 0x72u) {
    return Fail("unexpected ATS T0 (expected 0x72): " +
                Iso14443Phy::FormatHex(payload));
  }
  fsc_ = FsciToBytes(static_cast<std::uint8_t>(t0 & 0x0Fu));
  std::size_t hist_off = 2;
  if ((t0 & 0x10u) != 0) ++hist_off;
  if ((t0 & 0x20u) != 0) ++hist_off;
  if ((t0 & 0x40u) != 0) ++hist_off;
  if (hist_off > payload.size()) {
    return Fail("truncated ATS interface bytes: " +
                Iso14443Phy::FormatHex(payload));
  }
  const std::vector<std::uint8_t> hist(
      payload.begin() + static_cast<std::ptrdiff_t>(hist_off), payload.end());
  if (hist != std::vector<std::uint8_t>{'C', 'C', 'C', 'D'}) {
    return Fail("unexpected ATS historical bytes: " +
                Iso14443Phy::FormatHex(hist));
  }
  block_num_ = 0;
  std::cout << "ISO14443 RATS -> ATS " << Iso14443Phy::FormatHex(payload)
            << " (FSC=" << fsc_ << ", hist=\"CCCD\", FDT=" << phy_.LastFdt()
            << " cycles)" << std::endl;
  ScheduleNext(Step::Pps, kInterFrameCycles);
  return Result::Running;
}

Iso14443Reader::Result Iso14443Reader::HandleGetChallenge(
    const std::vector<std::uint8_t> &payload) {
  if (payload.size() != 19 ||
      payload[0] != static_cast<std::uint8_t>(kPcbIBlock | block_num_) ||
      payload[17] != 0x90u || payload[18] != 0x00u) {
    return Fail("unexpected GET CHALLENGE reply: " +
                Iso14443Phy::FormatHex(payload));
  }
  bool all_zero = true;
  for (std::size_t i = 1; i <= 16; ++i) {
    if (payload[i] != 0) all_zero = false;
  }
  if (all_zero) {
    return Fail("GET CHALLENGE returned all-zero bytes");
  }
  block_num_ ^= 1u;
  const std::vector<std::uint8_t> challenge(payload.begin() + 1,
                                            payload.begin() + 17);
  std::cout << "ISO14443 GET CHALLENGE -> "
            << Iso14443Phy::FormatHex(challenge) << " 90 00 (FDT="
            << phy_.LastFdt() << " cycles)" << std::endl;
  ScheduleNext(Step::EchoChainTx, kInterFrameCycles);
  return Result::Running;
}

Iso14443Reader::Result Iso14443Reader::HandleEchoChainRxBlock(
    const std::vector<std::uint8_t> &payload) {
  if (payload.empty()) {
    return Fail("empty I-block payload");
  }
  const std::uint8_t pcb = payload[0];
  const std::uint8_t expected_pcb =
      static_cast<std::uint8_t>(kPcbIBlock | block_num_);
  if ((pcb & ~kPcbChainBit) != expected_pcb) {
    std::ostringstream oss;
    oss << "unexpected I-block PCB 0x" << std::hex << std::uppercase
        << std::setw(2) << std::setfill('0') << static_cast<unsigned>(pcb)
        << ", expected 0x" << std::setw(2)
        << static_cast<unsigned>(expected_pcb) << " (or chained)";
    return Fail(oss.str());
  }
  chain_rx_apdu_.insert(chain_rx_apdu_.end(), payload.begin() + 1,
                        payload.end());
  ++chain_rx_blocks_;
  block_num_ ^= 1u;

  if ((pcb & kPcbChainBit) != 0) {
    if (chain_rx_blocks_ > 16) {
      return Fail("too many chained PICC I-blocks");
    }
    ScheduleNext(Step::EchoChainRxAck, kInterFrameCycles);
    return Result::Running;
  }

  if (chain_tx_blocks_ < 3 || chain_rx_blocks_ < 3) {
    std::ostringstream oss;
    oss << "expected >=3 chained blocks in both directions, got TX="
        << chain_tx_blocks_ << " RX=" << chain_rx_blocks_;
    return Fail(oss.str());
  }
  std::vector<std::uint8_t> expected_rapdu = chain_pattern_;
  expected_rapdu.push_back(0x90);
  expected_rapdu.push_back(0x00);
  if (chain_rx_apdu_ != expected_rapdu) {
    std::ostringstream oss;
    oss << "echoed R-APDU mismatch (len=" << chain_rx_apdu_.size()
        << ", expected " << expected_rapdu.size() << ")";
    return Fail(oss.str());
  }
  std::cout << "ISO14443 ECHO_CHAIN -> 64 bytes echoed + 90 00 (TX "
            << chain_tx_blocks_ << " blocks, RX " << chain_rx_blocks_
            << " blocks, last FDT=" << phy_.LastFdt() << " cycles)"
            << std::endl;
  ScheduleNext(Step::WtxTest, kInterFrameCycles);
  return Result::Running;
}

Iso14443Reader::Result Iso14443Reader::HandleWtxOrReply(
    const std::vector<std::uint8_t> &payload) {
  if (payload.size() == 2 && payload[0] == kPcbSWtx) {
    const std::uint8_t wtxm = static_cast<std::uint8_t>(payload[1] & 0x3Fu);
    if (wtxm < 1 || wtxm > 59) {
      return Fail("S(WTX) WTXM out of range (1..59)");
    }
    if (++wtx_count_ > 8) {
      return Fail("excessive S(WTX) requests");
    }
    wtx_wtxm_ = wtxm;
    std::cout << "ISO14443 S(WTX) #" << wtx_count_
              << " received (WTXM=" << static_cast<unsigned>(wtxm)
              << ", FDT=" << phy_.LastFdt() << " cycles)" << std::endl;
    ScheduleNext(Step::WtxReply, kInterFrameCycles);
    return Result::Running;
  }

  if (wtx_count_ == 0) {
    return Fail("expected at least one S(WTX) before final I-block");
  }
  const std::vector<std::uint8_t> expected = {
      static_cast<std::uint8_t>(kPcbIBlock | block_num_), 0x4F, 0x4B, 0x90,
      0x00};
  if (payload != expected) {
    return Fail("unexpected WTX_TEST reply: " + Iso14443Phy::FormatHex(payload));
  }
  block_num_ ^= 1u;
  std::cout << "ISO14443 WTX_TEST -> 4F 4B 90 00 (after " << wtx_count_
            << " S(WTX), FDT=" << phy_.LastFdt() << " cycles)" << std::endl;
  ScheduleNext(Step::SwitchUid7, kInterFrameCycles);
  return Result::Running;
}

Iso14443Reader::Result Iso14443Reader::HandleResponse(Vvp_top &top,
                                                      bool timed_out) {
  if (phy_.ExpectSilence()) {
    if (!timed_out) {
      return Fail("unexpected PICC response while silence expected");
    }
    return HandleSilence(top);
  }

  if (timed_out) {
    if (step_ == Step::ReqaPoll && reqa_polls_ < kMaxReqaPolls) {
      ++reqa_polls_;
      ScheduleNext(Step::ReqaPoll, kInterFrameCycles);
      return Result::Running;
    }
    return Fail("response timed out");
  }

  std::string error;
  if (!phy_.VerifyFdt(error)) {
    return Fail(error);
  }
  if (step_ == Step::AnticollPartial) {
    return HandleAnticollPartial();
  }

  const bool expect_crc =
      !(step_ == Step::ReqaPoll || step_ == Step::AnticollFull ||
        step_ == Step::WupaUid7 || step_ == Step::Anticoll7Cl1 ||
        step_ == Step::Anticoll7Cl2);

  std::vector<std::uint8_t> payload;
  if (!phy_.DecodeStandardFrame(expect_crc, payload, error)) {
    return Fail(error);
  }

  const std::string hex = Iso14443Phy::FormatHex(payload);
  const std::string fdt = std::to_string(phy_.LastFdt());

  switch (step_) {
    case Step::ReqaPoll:
      return ExpectExactReply(
          payload, {0x04, 0x00}, "unexpected ATQA: ",
          "ISO14443 REQA -> ATQA " + hex + " (FDT=" + fdt +
              " cycles, polls=" + std::to_string(reqa_polls_ + 1) + ")",
          Step::AnticollPartial);

    case Step::AnticollFull:
      return ExpectExactReply(
          payload, {0x43, 0x43, 0x43, 0x44, 0x07}, "unexpected CL1 UID+BCC: ",
          "ISO14443 ANTICOLL CL1 (NVB=0x20) -> " + hex + " (FDT=" + fdt +
              " cycles)",
          Step::SelectCl1);

    case Step::SelectCl1:
      return ExpectExactReply(
          payload, {0x20}, "unexpected SAK: ",
          "ISO14443 SELECT CL1 -> SAK " + hex + " (FDT=" + fdt + " cycles)",
          Step::Rats);

    case Step::Rats:
      return HandleRats(payload);

    case Step::Pps:
      return ExpectExactReply(
          payload, {0xD0}, "unexpected PPS reply: ",
          "ISO14443 PPS -> " + hex + " (FDT=" + fdt + " cycles)",
          Step::SelectAid);

    case Step::SelectAid:
      return ExpectIBlockReply(payload, {0x90, 0x00}, /*toggle_block_num=*/true,
                               "unexpected SELECT AID reply: ",
                               "ISO14443 SELECT AID -> 90 00",
                               Step::CrcErrorSilence);

    case Step::GetVersion:
      // Keep block_num_ unchanged so next step tests R(NAK) retransmission.
      return ExpectIBlockReply(
          payload, {0x01, 0x90, 0x00}, /*toggle_block_num=*/false,
          "unexpected GET VERSION reply: ", "ISO14443 GET VERSION -> 01 90 00",
          Step::GetVersionNakRetry);

    case Step::GetVersionNakRetry:
      return ExpectIBlockReply(
          payload, {0x01, 0x90, 0x00}, /*toggle_block_num=*/true,
          "unexpected R(NAK) retransmit: ",
          "ISO14443 R(NAK) retry -> 01 90 00 retransmitted identically",
          Step::GetChallenge);

    case Step::GetChallenge:
      return HandleGetChallenge(payload);

    case Step::EchoChainTx:
      if (chain_tx_offset_ < chain_tx_apdu_.size()) {
        const std::vector<std::uint8_t> expected_ack = {
            static_cast<std::uint8_t>(kPcbRAck | block_num_)};
        if (payload != expected_ack) {
          return Fail("expected R(ACK) for chained TX chunk, got: " + hex);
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

    case Step::SwitchUid7:
      return ExpectIBlockReply(payload, {0x90, 0x00}, /*toggle_block_num=*/true,
                               "unexpected SWITCH_UID7 reply: ",
                               "ISO14443 SWITCH_UID7 -> 90 00", Step::Deselect);

    case Step::Deselect:
      return ExpectExactReply(
          payload, {kPcbSDeselect}, "unexpected S(DESELECT) reply: ",
          "ISO14443 S(DESELECT) -> C2 (FDT=" + fdt + " cycles)",
          Step::HaltReqaSilence);

    case Step::WupaUid7:
      return ExpectExactReply(
          payload, {0x44, 0x00}, "unexpected 7-byte UID ATQA: ",
          "ISO14443 WUPA (7B UID) -> ATQA " + hex + " (FDT=" + fdt + " cycles)",
          Step::Anticoll7Cl1);

    case Step::Anticoll7Cl1:
      return ExpectExactReply(
          payload, {0x88, 0x04, 0x11, 0x22, 0xBF}, "unexpected 7B CL1 UID+BCC: ",
          "ISO14443 ANTICOLL CL1 (7B) -> " + hex + " (FDT=" + fdt + " cycles)",
          Step::Select7Cl1);

    case Step::Select7Cl1:
      return ExpectExactReply(
          payload, {0x04}, "unexpected 7B CL1 SAK (expected 0x04): ",
          "ISO14443 SELECT CL1 (7B) -> SAK " + hex +
              " (cascade, FDT=" + fdt + " cycles)",
          Step::Anticoll7Cl2);

    case Step::Anticoll7Cl2:
      return ExpectExactReply(
          payload, {0x33, 0x44, 0x55, 0x66, 0x44}, "unexpected 7B CL2 UID+BCC: ",
          "ISO14443 ANTICOLL CL2 (7B) -> " + hex + " (FDT=" + fdt + " cycles)",
          Step::Select7Cl2);

    case Step::Select7Cl2:
      return ExpectExactReply(
          payload, {0x20}, "unexpected 7B CL2 SAK (expected 0x20): ",
          "ISO14443 SELECT CL2 (7B) -> SAK " + hex +
              " (complete, FDT=" + fdt + " cycles)",
          Step::HltaSilence);

    default:
      return Fail("unexpected response in state");
  }
}

Iso14443Reader::Result Iso14443Reader::Tick(Vvp_top &top) {
  ++cycles_;

  if (phy_.IsIdle()) {
    phy_.DriveIdle(top);
    if (cycles_ < wait_until_) {
      return Result::Running;
    }
    const Result r = AdvanceStep(top);
    if (r != Result::Running) {
      return r;
    }
    if (!phy_.IsIdle()) {
      std::string error;
      (void)phy_.Tick(top, cycles_, error);
    }
    return Result::Running;
  }

  std::string error;
  const auto event = phy_.Tick(top, cycles_, error);
  if (event == Iso14443Phy::Event::Error) {
    return Fail(error);
  }
  if (event == Iso14443Phy::Event::FrameReady ||
      event == Iso14443Phy::Event::TimedOut) {
    return HandleResponse(top, event == Iso14443Phy::Event::TimedOut);
  }
  return Result::Running;
}
