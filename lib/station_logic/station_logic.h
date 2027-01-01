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

// ---- Rain ----

// Saved to flash as raw bytes: change the storage key if the layout changes.
struct TRainState {
  uint32_t u32Day;     // local date as YYYYMMDD, 0 = not known yet
  float fTotalMm;      // rain since local midnight
  float fLastCounterMm; // last cumulative value read from the sensor
};

class CRainTracker {
public:
  void vRestore(const TRainState &stState) { m_stState = stState; }
  const TRainState &stGetState() const { return m_stState; }

  // A counter lower than the last one means that the sensor restarted from zero.
  void vAddCounter(float fCounterMm);
  // Returns true when a new day started and the total was cleared.
  bool bSetDay(uint32_t u32Day);
  // Call after deliberately power cycling the sensor.
  void vCounterCleared() { m_stState.fLastCounterMm = 0.0f; }

private:
  TRainState m_stState = {0, 0.0f, 0.0f};
};

// ---- Upload ----

enum : uint8_t {
  k_u8PendingClimate = 0x01,
  k_u8PendingWind = 0x02,
};

// Keeps data pending until an upload succeeds, and limits the request rate.
class CUploadQueue {
public:
  explicit CUploadQueue(uint32_t u32MinIntervalMs) : m_u32MinIntervalMs(u32MinIntervalMs) {}
  void vSetMinInterval(uint32_t u32MinIntervalMs) { m_u32MinIntervalMs = u32MinIntervalMs; }

  void vMark(uint8_t u8Flags) { m_u8Pending |= u8Flags; }
  uint8_t u8GetPending() const { return m_u8Pending; }
  bool bIsDue(uint32_t u32NowMs) const;
  void vOnAttempt(uint32_t u32NowMs, uint8_t u8SentFlags, bool bSuccess);

private:
  uint32_t m_u32MinIntervalMs;
  uint32_t m_u32LastAttemptMs = 0;
  bool m_bAttempted = false;
  uint8_t m_u8Pending = 0;
};

#endif // STATION_LOGIC_H
