#include "station_logic.h"

#include <math.h>

static constexpr float k_fMpsToKmph = 3.6f;

static constexpr int k_nDirectionStepDegrees = 45;
static constexpr float k_fDirectionToleranceVolts = 0.3f; // noise allowed outside the range

static constexpr float k_fDegToRad = 0.01745329252f;

float fVoltsToWindSpeedKmph(float fVolts, float fVoltsMin, float fVoltsMax, float fSpeedMaxMps) {
  if (!(fVolts > fVoltsMin)) {
    return 0.0f;
  }
  if (fVolts > fVoltsMax) {
    fVolts = fVoltsMax;
  }
  return (fVolts - fVoltsMin) / (fVoltsMax - fVoltsMin) * fSpeedMaxMps * k_fMpsToKmph;
}

bool bVoltsToWindDirection(float fVolts, float fVoltsMax, int &nDegrees) {
  if (!(fVolts >= -k_fDirectionToleranceVolts &&
        fVolts <= fVoltsMax + k_fDirectionToleranceVolts)) {
    return false;
  }
  nDegrees = static_cast<int>(lroundf(fVolts / (fVoltsMax / 7.0f))) * k_nDirectionStepDegrees;
  return true;
}

float fWrapDegrees(float fDegrees) {
  float fResult = fmodf(fDegrees, 360.0f);
  if (fResult < 0.0f) {
    fResult += 360.0f;
  }
  return fResult >= 359.95f ? 0.0f : fResult; // do not report 360.0
}

void CMeanAverager::vAdd(float fValue) {
  m_fSum += fValue;
  m_u32Count++;
}

bool CMeanAverager::bTakeAverage(float &fAverage) {
  const bool bValid = m_u32Count > 0;
  if (bValid) {
    fAverage = m_fSum / m_u32Count;
  }
  m_fSum = 0.0f;
  m_u32Count = 0;
  return bValid;
}

void CDirectionAverager::vAdd(float fDegrees) {
  m_fSumX += cosf(fDegrees * k_fDegToRad);
  m_fSumY += sinf(fDegrees * k_fDegToRad);
  m_u32Count++;
}

bool CDirectionAverager::bTakeAverage(float &fDegrees) {
  // Opposite headings cancel out and leave no meaningful average.
  const bool bValid = m_u32Count > 0 && hypotf(m_fSumX, m_fSumY) / m_u32Count > 0.01f;
  if (bValid) {
    fDegrees = fWrapDegrees(atan2f(m_fSumY, m_fSumX) / k_fDegToRad);
  }
  m_fSumX = 0.0f;
  m_fSumY = 0.0f;
  m_u32Count = 0;
  return bValid;
}

float fVapourPressureDeficit(float fTemperatureC, float fHumidityPct) {
  const float fSaturation = expf((16.78f * fTemperatureC - 116.9f) / (fTemperatureC + 237.3f));
  return fSaturation * (1.0f - fHumidityPct / 100.0f);
}

float fHeatIndexC(float fTemperatureC, float fHumidityPct) {
  const double dT = fTemperatureC * 9.0 / 5.0 + 32.0; // the formula works in Fahrenheit
  const double dH = fHumidityPct;
  if (dT < 80.0 || dH < 40.0) {
    return fTemperatureC; // outside the formula's range
  }
  const double dHeatIndex = -42.379 + 2.04901523 * dT + 10.14333127 * dH - 0.22475541 * dT * dH -
                            0.00683783 * dT * dT - 0.05481717 * dH * dH +
                            0.00122874 * dT * dT * dH + 0.00085282 * dT * dH * dH -
                            0.00000199 * dT * dT * dH * dH;
  if (dHeatIndex < dT) {
    return fTemperatureC;
  }
  return static_cast<float>((dHeatIndex - 32.0) * 5.0 / 9.0);
}

void CRainTracker::vAddCounter(float fCounterMm) {
  const float fLast = m_stState.fLastCounterMm;
  m_stState.fTotalMm += fCounterMm >= fLast ? fCounterMm - fLast : fCounterMm;
  m_stState.fLastCounterMm = fCounterMm;
}

bool CRainTracker::bSetDay(uint32_t u32Day) {
  if (m_stState.u32Day == u32Day) {
    return false;
  }
  const bool bNewDay = m_stState.u32Day != 0;
  m_stState.u32Day = u32Day;
  if (bNewDay) {
    m_stState.fTotalMm = 0.0f;
  }
  return bNewDay;
}

bool CUploadQueue::bIsDue(uint32_t u32NowMs) const {
  return m_u8Pending != 0 &&
         (!m_bAttempted || u32NowMs - m_u32LastAttemptMs >= m_u32MinIntervalMs);
}

void CUploadQueue::vOnAttempt(uint32_t u32NowMs, uint8_t u8SentFlags, bool bSuccess) {
  m_bAttempted = true;
  m_u32LastAttemptMs = u32NowMs;
  if (bSuccess) {
    m_u8Pending &= static_cast<uint8_t>(~u8SentFlags);
  }
}
