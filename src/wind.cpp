#include "wind.h"

#include <station_logic.h>

#include "config.h"
#include "sensors.h"
#include "settings.h"
#include "station.h"
#include "test_mode.h"
#include "uploader.h"

static CMeanAverager s_oSpeedAverager;
static CDirectionAverager s_oDirectionAverager;
static CSteadySampler s_oZero;
static uint32_t s_u32LastSampleMs = 0;
static uint32_t s_u32LastAverageMs = 0;

static void vSample() {
  float fVolts = NAN;
  int nDegrees = 0;

  g_stReadings.fWindSpeedVolts = NAN;
  g_stReadings.fWindDirectionVolts = NAN;

  if (bReadAdcVolts(k_u8ChannelWindSpeed, fVolts)) {
    g_stReadings.fWindSpeedVolts = fVolts;
    s_oSpeedAverager.vAdd(fVoltsToWindSpeedKmph(fVolts, g_stSettings.fWindVoltsMin,
                                                g_stSettings.fWindVoltsMax,
                                                g_stSettings.fWindSpeedMaxMps));
  }
  s_oZero.vAdd(g_stReadings.fWindSpeedVolts); // does nothing unless it was started
  if (bReadAdcVolts(k_u8ChannelWindDirection, fVolts)) {
    g_stReadings.fWindDirectionVolts = fVolts;
    if (bVoltsToWindDirection(fVolts, g_stSettings.fDirectionVoltsMax, nDegrees)) {
      s_oDirectionAverager.vAdd(nDegrees);
    }
  }
}

static void vPublishAverages() {
  g_stReadings.fWindSpeedKmph = NAN;
  g_stReadings.fWindDirectionDeg = NAN;
  const bool bSpeed = s_oSpeedAverager.bTakeAverage(g_stReadings.fWindSpeedKmph);
  const bool bDirection = s_oDirectionAverager.bTakeAverage(g_stReadings.fWindDirectionDeg);
  if (bDirection) {
    g_stReadings.fWindDirectionDeg =
        fWrapDegrees(g_stReadings.fWindDirectionDeg + g_stSettings.fDirectionOffsetDeg);
  }
  if (bSpeed || bDirection) {
    vUploadMarkWind();
  }
}

void vWindUpdate() {
  if (bIntervalElapsed(s_u32LastSampleMs, k_u32WindSampleMs)) {
    vSample();
  }
  if (!bTestMode() &&
      bIntervalElapsed(s_u32LastAverageMs, g_stSettings.u32WindAverageS * k_u32SecondMs)) {
    vPublishAverages();
  }
}

void vWindDiscard() {
  float fIgnored = 0.0f;
  s_oSpeedAverager.bTakeAverage(fIgnored);
  s_oDirectionAverager.bTakeAverage(fIgnored);
  s_oZero.vReset();
  s_u32LastAverageMs = millis();
}

void vWindZeroStart() { s_oZero.vStart(); }
const CSteadySampler &oWindZero() { return s_oZero; }
