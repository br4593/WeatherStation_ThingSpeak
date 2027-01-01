#ifndef CALIBRATION_H
#define CALIBRATION_H

// Calibration maths and test mode timing. No hardware access.

#include <stdint.h>

// Correction that makes the vane show fKnownDeg, between -180 and 180.
float fDirectionOffset(float fKnownDeg, float fSensorDeg);

// Correction for the BME280, from a known sea-level pressure.
float fPressureOffset(float fKnownSeaLevelHpa, float fSensorHpa, float fAltitudeM);

constexpr uint32_t k_u32WaterTestMinTips = 20; // fewer tips are too inaccurate

// 1 ml on 1 cm2 is 10 mm of rain.
float fWaterTestExpectedMm(float fMillilitres, float fFunnelCm2);
// fSensorMm is the sensor's own value, without the rain multiplier. Returns false if
// there is too little water for a useful result.
bool bWaterTestFactor(float fExpectedMm, float fSensorMm, uint32_t u32Tips, float &fFactor);

enum class ERainTest : uint8_t { Passed, NoSensor, NoTips, TooFew, TooMany };
// The bucket was tipped by hand.
ERainTest eCheckTips(bool bSensorOk, uint32_t u32Made, uint32_t u32Counted);
// Water was poured. fMeasuredMm includes the rain multiplier. Allows 10%, and always one tip,
// because water that stays in the bucket is not counted.
ERainTest eCheckWater(bool bSensorOk, float fExpectedMm, float fMeasuredMm, uint32_t u32Tips);

// Averages a few voltages and checks that they are steady.
class CSteadySampler {
public:
  enum class EState : uint8_t { Idle, Running, Steady, Failed };
  static constexpr uint8_t k_u8Samples = 10;
  static constexpr float k_fMaxSpreadVolts = 0.05f;

  void vStart();
  void vAdd(float fVolts); // NAN = the read failed
  void vReset() { m_eState = EState::Idle; }
  EState eGetState() const { return m_eState; }
  uint8_t u8GetCount() const { return m_u8Count; }
  float fGetAverage() const { return m_u8Count > 0 ? m_fSum / m_u8Count : 0.0f; }

private:
  EState m_eState = EState::Idle;
  uint8_t m_u8Count = 0;
  float m_fSum = 0.0f;
  float m_fMin = 0.0f;
  float m_fMax = 0.0f;
};

// Test mode ends by itself, so a forgotten test cannot stop the measurements for long.
class CTestTimer {
public:
  static constexpr uint32_t k_u32DurationMs = 15 * 60 * 1000;

  void vStart(uint32_t u32NowMs);
  void vStop() { m_bActive = false; }
  bool bIsActive() const { return m_bActive; }
  bool bIsExpired(uint32_t u32NowMs) const;
  uint32_t u32GetSecondsLeft(uint32_t u32NowMs) const;

private:
  bool m_bActive = false;
  uint32_t m_u32StartMs = 0;
};

#endif // CALIBRATION_H
