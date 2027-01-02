#include "history_log.h"

#include <Arduino.h>
#include <station_logic.h>

#include "local_clock.h"
#include "rain.h"
#include "station.h"
#include "station_mode.h"

RTC_NOINIT_ATTR static THistory s_stHistory;
static CMeanAverager s_oSpeed;
static CDirectionAverager s_oDirection;
static float s_fGust = NAN;
static uint32_t s_u32Step = 0; // the step that is being measured, 0 = time not known yet

void vHistoryLogBegin() { vHistoryBegin(s_stHistory); }

void vHistoryLogWind(float fSpeedKmh, float fDirectionDeg) {
  if (isfinite(fSpeedKmh)) {
    s_oSpeed.vAdd(fSpeedKmh);
    s_fGust = fmaxf(s_fGust, fSpeedKmh); // ignores NAN
  }
  if (isfinite(fDirectionDeg)) {
    s_oDirection.vAdd(fDirectionDeg);
  }
}

static void vFinishStep(uint32_t u32Step) {
  float fSpeed = NAN;
  float fDirection = NAN;
  s_oSpeed.bTakeAverage(fSpeed);
  s_oDirection.bTakeAverage(fDirection);
  const float fRain = fRainInStep(u32Step);
  // Zero while nothing was counted does not mean that it was dry.
  const bool bNoRain = g_stErrors.bRain || (!bRecording() && fRain == 0.0f);
  const float afValues[k_nHistoryValues] = {
      g_stErrors.bSht31 ? NAN : g_stReadings.fTemperatureC,
      g_stErrors.bSht31 ? NAN : g_stReadings.fHumidityPct,
      g_stErrors.bBme280 ? NAN : g_stReadings.fPressureHpa,
      fSpeed,
      s_fGust,
      fDirection,
      bNoRain ? NAN : fRain};
  s_fGust = NAN;
  vHistoryAdd(s_stHistory, u32Step, afValues);
}

void vHistoryLogUpdate() {
  static uint32_t s_u32LastMs = 0;
  TLocalTime stTime;
  if (!bIntervalElapsed(s_u32LastMs, 1000) || !bGetLocalTime(stTime)) {
    return;
  }
  const uint32_t u32Step = stTime.u32Epoch / k_u32HistoryStepS;
  if (u32Step == s_u32Step) {
    return;
  }
  if (s_u32Step != 0) {
    vFinishStep(s_u32Step);
  }
  s_u32Step = u32Step;
}

void vHistoryLogClearRain(uint32_t u32FirstEpoch) {
  vHistoryClearRain(s_stHistory, u32FirstEpoch / k_u32HistoryStepS);
}

const THistory &stHistoryLog() { return s_stHistory; }
