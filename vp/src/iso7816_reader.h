#ifndef CCCD_VP_ISO7816_READER_H_
#define CCCD_VP_ISO7816_READER_H_

#include <cstddef>
#include <cstdint>

class Vvp_top;

class Iso7816Reader {
 public:
  enum class Result { Running, Passed, Failed };

  // Called once on each rising edge of the reader's CLK output.
  Result Tick(Vvp_top &top);

 private:
  std::uint64_t cycles_ = 0;
  std::uint64_t reset_rise_ = 0;
  std::uint64_t start_at_ = 0;
  std::uint64_t deadline_ = 0;
  std::uint64_t sample_at_ = 0;
  std::uint64_t atr_start_ = 0;
  std::size_t step_ = 0;
  std::size_t sent_ticks_ = 0;
  std::size_t received_ = 0;
  unsigned rx_bit_ = 0;
  std::uint8_t rx_byte_ = 0;
};

#endif
