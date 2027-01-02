#include "station_mode.h"

#include <Preferences.h>
#include <calibration.h>

#include "config.h"
#include "local_clock.h"
#include "rain.h"
#include "sensors.h"
#include "settings.h"
#include "station.h"
#include "wind.h"

static constexpr char k_szStorageName[] = "station";
static constexpr char k_szKeyOff[] = "off";
static constexpr uint32_t k_u32TestMinutes = 15;
static constexpr uint32_t k_u32MaxSeconds = 4 * 60 * 60;

static EStationMode s_eMode = EStationMode::Run;
static CTestTimer s_oTimer;
static CStationState s_oState;
static uint32_t s_u32ChangedMs = 0;

// This memory survives a restart, but not a power cut. The second value proves the first.
RTC_NOINIT_ATTR static uint32_t s_u32SavedSeconds;
RTC_NOINIT_ATTR static uint32_t s_u32SavedCheck;
RTC_NOINIT_ATTR static TStateLog s_stLog;

static void vSaveSecondsLeft() {
  s_u32SavedSeconds = u32MaintenanceSecondsLeft();
  s_u32SavedCheck = ~s_u32SavedSeconds;
}

void vStationModeBegin() {
  vStateLogBegin(s_stLog);
  Preferences oStorage;
  if (oStorage.begin(k_szStorageName, true)) { // fails if the station was never off
    if (oStorage.isKey(k_szKeyOff) && oStorage.getBool(k_szKeyOff)) {
      s_eMode = EStationMode::Off;
    }
    oStorage.end();
  }
  const esp_reset_reason_t eReason = esp_reset_reason();
  const bool bKept = eReason != ESP_RST_POWERON && eReason != ESP_RST_BROWNOUT &&
                     s_u32SavedCheck == ~s_u32SavedSeconds &&
                     s_u32SavedSeconds <= k_u32MaxSeconds;
  if (s_eMode == EStationMode::Run && bKept && s_u32SavedSeconds > 0) {
    s_eMode = EStationMode::Maintenance;
    s_oTimer.vStart(millis(), s_u32SavedSeconds * k_u32SecondMs);
  }
  vSaveSecondsLeft();
}

void vMaintenanceStart(uint32_t u32Minutes) {
  const uint32_t u32Seconds =
      u32Minutes != 0 ? u32Minutes * 60 : max(k_u32TestMinutes * 60, u32MaintenanceSecondsLeft());
  vRainTestBegin(); // still counts what fell until now
  s_oTimer.vStart(millis(), u32Seconds * k_u32SecondMs);
  s_eMode = EStationMode::Maintenance;
  vSaveSecondsLeft();
  Serial.printf("Maintenance started for %lu s\n", static_cast<unsigned long>(u32Seconds));
}

// The readings from before or during a pause are not the weather of now.
static void vForgetWind() {
  vWindDiscard();
  g_stReadings.fWindSpeedKmph = NAN;
  g_stReadings.fWindDirectionDeg = NAN;
}

void vMaintenanceStop() {
  if (s_eMode != EStationMode::Maintenance) {
    return;
  }
  vRainSave(); // the last test water is skipped while maintenance is still on
  s_oTimer.vStop();
  s_eMode = EStationMode::Run;
  vSaveSecondsLeft();
  vForgetWind();
  vSensorsRecheck();
  vSensorsRefresh();
  Serial.println("Maintenance ended");
}

static bool bSaveOff(bool bOff) {
  Preferences oStorage;
  if (!oStorage.begin(k_szStorageName, false)) {
    return false;
  }
  const bool bSaved = oStorage.putBool(k_szKeyOff, bOff) == 1;
  oStorage.end();
  return bSaved;
}

bool bStationSwitchOff() {
  if (s_eMode == EStationMode::Off) {
    return true;
  }
  if (!bSaveOff(true)) {
    return false;
  }
  vRainSave(); // in maintenance this skips the last test water, otherwise it counts the rain
  s_oTimer.vStop();
  s_eMode = EStationMode::Off;
  vSaveSecondsLeft();
  vSensorsStop();
  vRainPause();
  vForgetWind();
  Serial.println("Station switched off");
  return true;
}

bool bStationSwitchOn() {
  if (s_eMode != EStationMode::Off) {
    return true;
  }
  if (!bSaveOff(false)) {
    return false;
  }
  s_eMode = EStationMode::Run;
  vRainResume();
  vSensorsRestart();
  vSensorsRefresh();
  vForgetWind();
  Serial.println("Station switched on");
  return true;
}

void vStationModeUpdate() {
  static uint32_t s_u32LastSaveMs = 0;
  if (s_oTimer.bIsExpired(millis())) {
    vMaintenanceStop();
  }
  if (bMaintenance() && bIntervalElapsed(s_u32LastSaveMs, k_u32SecondMs)) {
    vSaveSecondsLeft();
  }

  TLocalTime stTime;
  const uint32_t u32Epoch = bGetLocalTime(stTime) ? stTime.u32Epoch : 0;
  const TSensorHealth stHealth = {bRainChecked(), u8SensorsFitted(), u8SensorsFailing()};
  if (s_oState.bUpdate(millis(), s_eMode, stHealth)) {
    Serial.printf("State: %s %s\n", szStationState(s_oState.eGetState()),
                  strStationReason().c_str());
    if (bStateLogAdd(s_stLog, u32Epoch, s_oState.eGetState(), s_oState.u8GetFailing())) {
      s_u32ChangedMs = millis();
    }
  }
  const TStateChange *pstNewest = pstStateLogGet(s_stLog, 0);
  if (u32Epoch != 0 && pstNewest != nullptr && pstNewest->u32Epoch == 0) {
    vStateLogSetTime(s_stLog, u32Epoch - (millis() - s_u32ChangedMs) / k_u32SecondMs);
  }
}

bool bMaintenance() { return s_eMode == EStationMode::Maintenance; }
uint32_t u32MaintenanceSecondsLeft() { return s_oTimer.u32GetSecondsLeft(millis()); }
bool bMeasuring() { return s_eMode != EStationMode::Off; }
bool bRecording() { return s_eMode == EStationMode::Run; }

uint8_t u8SensorsFitted() {
  return (g_stSettings.u32NoWind ? 0 : k_u8SensorWind) |
         (g_stSettings.u32NoClimate ? 0 : k_u8SensorClimate) |
         (g_stSettings.u32NoPressure ? 0 : k_u8SensorPressure) |
         (g_stSettings.u32NoRain ? 0 : k_u8SensorRain);
}

uint8_t u8SensorsFailing() {
  if (!bMeasuring()) {
    return 0;
  }
  return u8SensorsFitted() & ((g_stErrors.bAds1115 ? k_u8SensorWind : 0) |
                              (g_stErrors.bSht31 ? k_u8SensorClimate : 0) |
                              (g_stErrors.bBme280 ? k_u8SensorPressure : 0) |
                              (g_stErrors.bRain ? k_u8SensorRain : 0));
}

EStationState eStationState() { return s_oState.eGetState(); }
uint8_t u8StationFailing() { return s_oState.u8GetFailing(); }

uint32_t u32StationSince() {
  const TStateChange *pstNewest = pstStateLogGet(s_stLog, 0);
  return pstNewest != nullptr && pstNewest->eState == eStationState() ? pstNewest->u32Epoch : 0;
}

String strStationReason() {
  char szReason[80];
  vStationReason(eStationState(), u8StationFailing(), szReason, sizeof(szReason));
  return szReason;
}

const TStateLog &stStateLog() { return s_stLog; }
