#ifndef STATION_LOGIC_H
#define STATION_LOGIC_H

// Calculations with no hardware access, so they can be unit tested on a PC.

#include <stdint.h>

// ---- Wind ----

// Maps fVoltsMin..fVoltsMax linearly to 0..fSpeedMaxMps (datasheet: 0-5 V = 0-30 m/s).
float fVoltsToWindSpeedKmph(float fVolts, float fVoltsMin, float fVoltsMax, float fSpeedMaxMps);

// Picks the nearest of eight evenly spaced voltages: 0 V = north, fVoltsMax = northwest.
// Returns false when the voltage is outside the sensor's range.
bool bVoltsToWindDirection(float fVolts, float fVoltsMax, int &nDegrees);

// Brings any angle into 0 <= angle < 360.
float fWrapDegrees(float fDegrees);

class CMeanAverager {
public:
  void vAdd(float fValue);
  bool bTakeAverage(float &fAverage); // false if there were no samples; always resets

private:
  float m_fSum = 0.0f;
  uint32_t m_u32Count = 0;
};

// Averages headings as unit vectors, so N (0) and NW (315) give 337.5, not 157.5.
class CDirectionAverager {
public:
  void vAdd(float fDegrees);
  bool bTakeAverage(float &fDegrees); // false if no samples or they cancel out; always resets

private:
  float m_fSumX = 0.0f;
  float m_fSumY = 0.0f;
  uint32_t m_u32Count = 0;
};

// ---- Climate ----

float fVapourPressureDeficit(float fTemperatureC, float fHumidityPct); // kPa
float fHeatIndexC(float fTemperatureC, float fHumidityPct);

// ---- Upload ----

enum : uint8_t {
  k_u8PendingClimate = 0x01,
  k_u8PendingWind = 0x02,
  k_u8PendingRain = 0x04,
};

// Keeps data pending until an upload succeeds, and limits the request rate. The wait
// doubles with every failure in a row, up to k_u32MaxRetryMs.
class CUploadQueue {
public:
  explicit CUploadQueue(uint32_t u32MinIntervalMs) : m_u32MinIntervalMs(u32MinIntervalMs) {}
  void vSetMinInterval(uint32_t u32MinIntervalMs) { m_u32MinIntervalMs = u32MinIntervalMs; }

  void vMark(uint8_t u8Flags) { m_u8Pending |= u8Flags; }
  uint8_t u8GetPending() const { return m_u8Pending; }
  bool bIsDue(uint32_t u32NowMs) const;
  void vOnAttempt(uint32_t u32NowMs, uint8_t u8SentFlags, bool bSuccess);

private:
  static constexpr uint32_t k_u32MaxRetryMs = 10 * 60 * 1000;

  uint32_t u32GetWaitMs() const;

  uint32_t m_u32MinIntervalMs;
  uint8_t m_u8Failures = 0;
  uint32_t m_u32LastAttemptMs = 0;
  bool m_bAttempted = false;
  uint8_t m_u8Pending = 0;
};

// ---- Config button ----

enum class EButtonEvent : uint8_t { None, OpenPortal, ResetSettings };

// Works with momentary and latching buttons: a button that is left down opens the
// portal once and does nothing more. Only repeated presses reset the settings.
class CButtonDecoder {
public:
  static constexpr uint32_t k_u32DebounceMs = 40;
  static constexpr uint32_t k_u32PortalMs = 3000;
  static constexpr uint32_t k_u32ResetWindowMs = 10000;
  static constexpr uint8_t k_u8ResetPresses = 3;

  // Call regularly with the raw button state.
  EButtonEvent eUpdate(bool bDown, uint32_t u32NowMs);

private:
  bool m_bRaw = true;
  bool m_bDown = true; // a button that is down at boot is ignored until released
  bool m_bIgnorePress = true;
  uint32_t m_u32RawChangeMs = 0;
  uint32_t m_u32DownMs = 0;
  uint32_t m_u32FirstPressMs = 0;
  uint8_t m_u8Presses = 0;
};

#endif // STATION_LOGIC_H
