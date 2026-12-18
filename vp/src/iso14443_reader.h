#ifndef CCCD_VP_ISO14443_READER_H_
#define CCCD_VP_ISO14443_READER_H_

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

class Vvp_top;

class Iso14443Reader {
 public:
  enum class Result { Running, Passed, Failed };

  // Called once on each rising edge of the 13.56 MHz RF carrier clock (rf_clk_i).
  Result Tick(Vvp_top &top);

  // ISO 14443-3A CRC_A (init 0x6363, reflected poly 0x8408) and odd parity.
  static std::uint16_t CrcA(const std::uint8_t *data, std::size_t len);
  static bool OddParity(std::uint8_t byte);

 private:
  enum class PhyPhase {
    Idle,       // Waiting until wait_until_ before starting next step
    Tx,         // Driving Modified Miller (100% ASK) on rf_rx_i
    RxWaitSof,  // Waiting for first PICC subcarrier pulse on rf_tx_o
    RxData,     // Decoding PICC Manchester ETUs on rf_tx_o until EOF
  };

  enum class FdtMode {
    None,
    Layer3Exact,  // Exact n=9: 1172 (last_bit=0) or 1236 (last_bit=1) +/- 2
    Layer4Grid,   // Grid n>=9: n*128 + (last_bit ? 84 : 20) +/- 2
  };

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

  void StartShortFrame(std::uint8_t cmd7, FdtMode fdt_mode,
                       std::uint64_t timeout_cycles,
                       bool expect_silence = false);
  void StartByteFrame(const std::vector<std::uint8_t> &bytes, bool append_crc,
                      bool corrupt_crc, FdtMode fdt_mode,
                      std::uint64_t timeout_cycles,
                      bool expect_silence = false);
  void StartBitAnticollFrame(std::uint8_t sel, std::uint8_t nvb,
                             const std::vector<std::uint8_t> &full_bytes,
                             std::uint8_t partial_byte, unsigned partial_bits,
                             std::uint64_t timeout_cycles);
  void BeginTx(const std::vector<bool> &bits, FdtMode fdt_mode,
               std::uint64_t timeout_cycles, bool expect_silence);

  void TickTx(Vvp_top &top);
  bool TickRx(Vvp_top &top, bool &frame_complete, bool &timed_out,
              std::string &error);

  bool VerifyFdt(std::string &error) const;
  bool DecodeStandardFrame(bool expect_crc, std::vector<std::uint8_t> &payload,
                           std::string &error) const;
  Result AdvanceStep(Vvp_top &top);
  Result HandleResponse(Vvp_top &top, bool timed_out);
  Result HandleEchoChainRxBlock(const std::vector<std::uint8_t> &payload);
  Result HandleWtxOrReply(const std::vector<std::uint8_t> &payload);
  Result Fail(const char *step, const std::string &reason);
  void ScheduleNext(Step next_step, std::uint64_t delay_cycles);

  std::uint64_t cycles_ = 0;
  std::uint64_t wait_until_ = 0;
  Step step_ = Step::FieldOn;
  PhyPhase phase_ = PhyPhase::Idle;

  // Modified Miller TX state.
  std::vector<std::uint8_t> tx_symbols_;  // 0=Y, 1=Z, 2=X per ETU
  std::size_t tx_sym_idx_ = 0;
  unsigned tx_etu_pos_ = 0;
  bool last_tx_bit_ = false;
  bool prev_rf_rx_ = true;
  std::uint64_t last_pause_rise_ = 0;

  // Manchester RX state.
  bool expect_silence_ = false;
  FdtMode fdt_mode_ = FdtMode::None;
  std::uint64_t rx_timeout_cycles_ = 0;
  std::uint64_t rx_deadline_ = 0;
  std::uint64_t rx_fdt_ = 0;
  bool rx_in_sof_ = true;
  unsigned rx_etu_pos_ = 0;
  unsigned rx_h1_ones_ = 0;
  unsigned rx_h2_ones_ = 0;
  std::vector<bool> rx_bits_;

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
