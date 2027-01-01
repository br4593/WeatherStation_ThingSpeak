#ifndef WIFI_SIGNAL_H
#define WIFI_SIGNAL_H

// Turns the WiFi signal strength into a steady level from 1 to 4. No hardware access.

#include <stdint.h>

class CWifiSignal {
public:
  // One reading in dBm. Anything that is not below 0 is a failed reading and is ignored.
  void vAdd(int nDbm);
  void vDisconnected(); // the next reading starts a new average

  uint8_t u8GetLevel() const { return m_u8Level; } // 4 = excellent, 1 = weak, 0 = not known
  int nGetDbm() const; // the average, 0 = not known
  // Single readings since the start, 0 = none yet
  int nGetWeakest() const { return m_nWeakest; }
  int nGetStrongest() const { return m_nStrongest; }

private:
  float m_fAverage = 0.0f;
  int m_nWeakest = 0;
  int m_nStrongest = 0;
  uint8_t m_u8Level = 0;
};

#endif // WIFI_SIGNAL_H
