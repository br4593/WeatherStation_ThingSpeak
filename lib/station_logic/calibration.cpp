#include "calibration.h"

#include <math.h>

float fDirectionOffset(float fKnownDeg, float fSensorDeg) {
  return remainderf(fKnownDeg - fSensorDeg, 360.0f);
}

float fPressureOffset(float fKnownSeaLevelHpa, float fSensorHpa, float fAltitudeM) {
  // The reverse of seaLevelForAltitude() in the BME280 driver.
  return fKnownSeaLevelHpa * powf(1.0f - fAltitudeM / 44330.0f, 5.255f) - fSensorHpa;
}

float fWaterTestExpectedMm(float fMillilitres, float fFunnelCm2) {
  return fMillilitres * 10.0f / fFunnelCm2;
}

bool bWaterTestFactor(float fExpectedMm, float fSensorMm, uint32_t u32Tips, float &fFactor) {
  if (u32Tips < k_u32WaterTestMinTips || !(fSensorMm > 0.0f) || !(fExpectedMm > 0.0f)) {
    return false;
  }
  fFactor = fExpectedMm / fSensorMm;
  return true;
}

ERainTest eCheckTips(bool bSensorOk, uint32_t u32Made, uint32_t u32Counted) {
  if (!bSensorOk) {
    return ERainTest::NoSensor;
  }
  if (u32Counted == 0) {
    return ERainTest::NoTips;
  }
  return u32Counted == u32Made  ? ERainTest::Passed
         : u32Counted < u32Made ? ERainTest::TooFew
                                : ERainTest::TooMany;
}

ERainTest eCheckWater(bool bSensorOk, float fExpectedMm, float fMeasuredMm, uint32_t u32Tips) {
  if (!bSensorOk) {
    return ERainTest::NoSensor;
  }
  if (u32Tips == 0) {
    return ERainTest::NoTips;
  }
  const float fAllowed = fmaxf(fExpectedMm * 0.1f, fMeasuredMm / u32Tips) * 1.0001f;
  const float fDifference = fMeasuredMm - fExpectedMm;
  return fabsf(fDifference) <= fAllowed ? ERainTest::Passed
         : fDifference < 0.0f           ? ERainTest::TooFew
                                        : ERainTest::TooMany;
}

void CSteadySampler::vStart() {
  m_eState = EState::Running;
  m_u8Count = 0;
  m_fSum = 0.0f;
}

void CSteadySampler::vAdd(float fVolts) {
  if (m_eState != EState::Running) {
    return;
  }
  if (!isfinite(fVolts)) {
    m_eState = EState::Failed;
    return;
  }
  m_fMin = m_u8Count == 0 ? fVolts : fminf(m_fMin, fVolts);
  m_fMax = m_u8Count == 0 ? fVolts : fmaxf(m_fMax, fVolts);
  m_fSum += fVolts;
  m_u8Count++;
  if (m_u8Count >= k_u8Samples) {
    m_eState = m_fMax - m_fMin <= k_fMaxSpreadVolts ? EState::Steady : EState::Failed;
  }
}

void CTestTimer::vStart(uint32_t u32NowMs, uint32_t u32DurationMs) {
  m_bActive = true;
  m_u32StartMs = u32NowMs;
  m_u32DurationMs = u32DurationMs;
}

bool CTestTimer::bIsExpired(uint32_t u32NowMs) const {
  return m_bActive && u32NowMs - m_u32StartMs >= m_u32DurationMs;
}

uint32_t CTestTimer::u32GetSecondsLeft(uint32_t u32NowMs) const {
  if (!m_bActive || bIsExpired(u32NowMs)) {
    return 0;
  }
  return (m_u32DurationMs - (u32NowMs - m_u32StartMs)) / 1000;
}
