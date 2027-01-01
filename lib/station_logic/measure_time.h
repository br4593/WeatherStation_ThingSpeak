#ifndef MEASURE_TIME_H
#define MEASURE_TIME_H

// When something was measured last, also if the clock was not set yet. No hardware access.

#include <stdint.h>

// Epochs are seconds since 1970, UTC. 0 = the time is not known.
class CMeasureTime {
public:
  void vMark(uint32_t u32NowMs, uint32_t u32NowEpoch) {
    m_bMeasured = true;
    m_u32Ms = u32NowMs;
    m_u32Epoch = u32NowEpoch;
  }
  // Gives the same answer until the next measurement. One from before the clock was set is
  // dated as soon as the time is known.
  uint32_t u32GetEpoch(uint32_t u32NowMs, uint32_t u32NowEpoch) {
    if (m_bMeasured && m_u32Epoch == 0 && u32NowEpoch != 0) {
      m_u32Epoch = u32NowEpoch - (u32NowMs - m_u32Ms) / 1000;
    }
    return m_u32Epoch;
  }

private:
  bool m_bMeasured = false;
  uint32_t m_u32Ms = 0;
  uint32_t m_u32Epoch = 0;
};

#endif // MEASURE_TIME_H
