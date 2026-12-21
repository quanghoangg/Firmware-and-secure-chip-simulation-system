#ifndef CCCD_VP_ISO14443_READER_H_
#define CCCD_VP_ISO14443_READER_H_

#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <string>
#include <vector>

#include "iso14443_phy.h"

class Vvp_top;

class Iso14443Reader {
 public:
  enum class Result { Running, Passed, Failed };

  // Called once on each rising edge of the 13.56 MHz RF carrier clock (rf_clk_i).
  Result Tick(Vvp_top &top);

  // ISO 14443-3A CRC_A (init 0x6363, reflected poly 0x8408) and odd parity.
  static std::uint16_t CrcA(const std::uint8_t *data, std::size_t len) {
    return Iso14443Phy::CrcA(data, len);
  }
  static bool OddParity(std::uint8_t byte) {
    return Iso14443Phy::OddParity(byte);
  }

 private:
  enum class Step {
    FieldOn,
    ReqaPoll,
    AnticollPartial,
    AnticollFull,
    SelectCl1,
    Rats,
    Pps,
    SelectAid,
    CrcErrorSilence,
    GetVersion,
    GetVersionNakRetry,
    GetChallenge,
    EchoChainTx,
    EchoChainRxAck,
    WtxTest,
    WtxReply,
    SwitchUid7,
    Deselect,
    HaltReqaSilence,
    WupaUid7,
    Anticoll7Cl1,
    Select7Cl1,
    Anticoll7Cl2,
    Select7Cl2,
    HltaSilence,
    HltaReqaSilence,
    Done,
  };

  void SendLayer3(const std::vector<std::uint8_t> &bytes, bool append_crc);
  void SendLayer4(const std::vector<std::uint8_t> &bytes);
  void SendIBlock(std::initializer_list<std::uint8_t> apdu,
                  bool corrupt_crc = false);
  void SendNextEchoChainBlock();

  Result AdvanceStep(Vvp_top &top);
  Result HandleResponse(Vvp_top &top, bool timed_out);
  Result HandleSilence(Vvp_top &top);
  Result HandleAnticollPartial();
  Result HandleRats(const std::vector<std::uint8_t> &payload);
  Result HandleGetChallenge(const std::vector<std::uint8_t> &payload);
  Result HandleEchoChainRxBlock(const std::vector<std::uint8_t> &payload);
  Result HandleWtxOrReply(const std::vector<std::uint8_t> &payload);

  Result ExpectExactReply(const std::vector<std::uint8_t> &payload,
                          std::initializer_list<std::uint8_t> expected,
                          const char *err_prefix, const std::string &ok_msg,
                          Step next_step);
  Result ExpectIBlockReply(const std::vector<std::uint8_t> &payload,
                           std::initializer_list<std::uint8_t> expected_inf,
                           bool toggle_block_num, const char *err_prefix,
                           const char *ok_msg, Step next_step);
  Result Fail(const std::string &reason) const;
  void ScheduleNext(Step next_step, std::uint64_t delay_cycles);

  Iso14443Phy phy_;
  std::uint64_t cycles_ = 0;
  std::uint64_t wait_until_ = 0;
  Step step_ = Step::FieldOn;

  // Session & T=CL state.
  unsigned reqa_polls_ = 0;
  std::size_t fsc_ = 32;
  std::uint8_t block_num_ = 0;
  std::vector<std::uint8_t> chain_pattern_;
  std::vector<std::uint8_t> chain_tx_apdu_;
  std::size_t chain_tx_offset_ = 0;
  unsigned chain_tx_blocks_ = 0;
  std::vector<std::uint8_t> chain_rx_apdu_;
  unsigned chain_rx_blocks_ = 0;
  unsigned wtx_count_ = 0;
  std::uint8_t wtx_wtxm_ = 0;
};

#endif
