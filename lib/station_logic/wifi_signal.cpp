#include "wifi_signal.h"

#include <math.h>

static constexpr float k_fNewShare = 0.25f; // how much a new reading counts in the average
// The average must be this far past a limit before the level changes, so it does not flicker.
static constexpr float k_fMarginDb = 1.5f;

static uint8_t u8LevelFor(float fDbm) {
  return fDbm >= -60.0f ? 4 : fDbm >= -67.0f ? 3 : fDbm >= -75.0f ? 2 : 1;
}

void CWifiSignal::vAdd(int nDbm) {
  if (nDbm >= 0) {
    return;
  }
  m_nWeakest = m_nWeakest == 0 || nDbm < m_nWeakest ? nDbm : m_nWeakest;
  m_nStrongest = m_nStrongest == 0 || nDbm > m_nStrongest ? nDbm : m_nStrongest;
  if (m_u8Level == 0) {
    m_fAverage = static_cast<float>(nDbm);
    m_u8Level = u8LevelFor(m_fAverage);
    return;
  }
  m_fAverage += (nDbm - m_fAverage) * k_fNewShare;
  const uint8_t u8Up = u8LevelFor(m_fAverage - k_fMarginDb);
  const uint8_t u8Down = u8LevelFor(m_fAverage + k_fMarginDb);
  if (u8Up > m_u8Level) {
    m_u8Level = u8Up;
  } else if (u8Down < m_u8Level) {
    m_u8Level = u8Down;
  }
}

void CWifiSignal::vDisconnected() { m_u8Level = 0; }

int CWifiSignal::nGetDbm() const {
  return m_u8Level == 0 ? 0 : static_cast<int>(lroundf(m_fAverage));
}
