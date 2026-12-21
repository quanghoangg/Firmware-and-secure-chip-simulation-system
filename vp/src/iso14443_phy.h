#ifndef CCCD_VP_ISO14443_PHY_H_
#define CCCD_VP_ISO14443_PHY_H_

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

class Vvp_top;

// ISO 14443-2/3A RF physical layer for the VP PCD reader model:
// Modified Miller (100% ASK) TX framing, 847.5 kHz Manchester subcarrier RX
// decoding, odd parity, CRC_A, and exact Frame Delay Time (FDT) verification.
class Iso14443Phy {
 public:
  enum class FdtMode {
    None,
    Layer3Exact,  // Exact n=9: 1172 (last_bit=0) or 1236 (last_bit=1) +/- 2
    Layer4Grid,   // Grid n>=9: n*128 + (last_bit ? 84 : 20) +/- 2
  };

  enum class Event {
    Busy,
    FrameReady,
    TimedOut,
    Error,
  };

  // ISO 14443-3A CRC_A (init 0x6363, reflected poly 0x8408) and odd parity.
  static std::uint16_t CrcA(const std::uint8_t *data, std::size_t len);
  static bool OddParity(std::uint8_t byte);
  static std::vector<bool> BuildByteStreamBits(
      const std::vector<std::uint8_t> &bytes);
  static std::string FormatHex(const std::vector<std::uint8_t> &bytes);

  void SetField(Vvp_top &top, bool on);
  void DriveIdle(Vvp_top &top);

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

  Event Tick(Vvp_top &top, std::uint64_t cycle, std::string &error);

  bool VerifyFdt(std::string &error) const;
  bool DecodeStandardFrame(bool expect_crc, std::vector<std::uint8_t> &payload,
                           std::string &error) const;

  bool IsIdle() const { return phase_ == Phase::Idle; }
  bool ExpectSilence() const { return expect_silence_; }
  std::uint64_t LastFdt() const { return rx_fdt_; }
  const std::vector<bool> &RxBits() const { return rx_bits_; }

 private:
  enum class Phase {
    Idle,       // Carrier unmodulated; waiting for protocol layer
    Tx,         // Driving Modified Miller (100% ASK) on rf_rx_i
    RxWaitSof,  // Waiting for first PICC subcarrier pulse on rf_tx_o
    RxData,     // Decoding PICC Manchester ETUs on rf_tx_o until EOF
  };

  void BeginTx(const std::vector<bool> &bits, FdtMode fdt_mode,
               std::uint64_t timeout_cycles, bool expect_silence);
  void TickTx(Vvp_top &top, std::uint64_t cycle);
  Event TickRx(Vvp_top &top, std::uint64_t cycle, std::string &error);

  Phase phase_ = Phase::Idle;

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
};

#endif
