#include "web_debug.h"

#include <calibration.h>
#include <rain_tracker.h>
#include <station_logic.h>

#include "config.h"
#include "i2c_scan.h"
#include "rain.h"
#include "sensors.h"
#include "settings.h"
#include "station.h"
#include "station_mode.h"
#include "web_auth.h"
#include "web_json.h"
#include "wind.h"

static constexpr float k_fMaxCalmVolts = 1.5f;

static WebServer *s_pServer = nullptr;

static float fReadSensorDirection(float fVolts) {
  int nDegrees = 0;
  return bVoltsToWindDirection(fVolts, g_stSettings.fDirectionVoltsMax, nDegrees)
             ? static_cast<float>(nDegrees)
             : NAN;
}

static void vAddWind(String &strJson) {
  float afVolts[4] = {NAN, NAN, NAN, NAN};
  for (uint8_t i = 0; i < 4; i++) {
    bReadAdcVolts(i, afVolts[i]);
  }
  vAddBool(strJson, "ads", !g_stErrors.bAds1115);
  vAddNumber(strJson, "v0", afVolts[0]);
  vAddNumber(strJson, "v1", afVolts[1]);
  vAddNumber(strJson, "v2", afVolts[2]);
  vAddNumber(strJson, "v3", afVolts[3]);

  const float fSpeedVolts = afVolts[k_u8ChannelWindSpeed];
  const float fSensorDirection = fReadSensorDirection(afVolts[k_u8ChannelWindDirection]);
  vAddNumber(strJson, "speed", fWindSpeedFrom(fSpeedVolts, g_stSettings));
  vAddNumber(strJson, "rangeMin", g_stSettings.fWindVoltsMin);
  vAddNumber(strJson, "rangeMax", g_stSettings.fWindVoltsMax);
  vAddNumber(strJson, "rangeSpeed", g_stSettings.fWindSpeedMaxMps);
  vAddNumber(strJson, "sensorDir", fSensorDirection);
  vAddNumber(strJson, "dir", fWrapDegrees(fSensorDirection + g_stSettings.fDirectionOffsetDeg));

  const CSteadySampler &oZero = oWindZero();
  vAddInteger(strJson, "zeroState", static_cast<long>(oZero.eGetState()));
  vAddInteger(strJson, "zeroCount", oZero.u8GetCount());
  vAddNumber(strJson, "zero", oZero.fGetAverage());
}

static void vAddClimate(String &strJson) {
  const TRawClimate stRaw = stSensorsReadRaw();
  TReadings stCorrected;
  vSensorsCorrect(stRaw, stCorrected);
  vAddBool(strJson, "sht", !g_stErrors.bSht31);
  vAddBool(strJson, "bme", !g_stErrors.bBme280);
  vAddNumber(strJson, "rawT", stRaw.fTemperatureC);
  vAddNumber(strJson, "rawH", stRaw.fHumidityPct);
  vAddNumber(strJson, "rawP", stRaw.fPressureHpa);
  vAddNumber(strJson, "t", stCorrected.fTemperatureC);
  vAddNumber(strJson, "h", stCorrected.fHumidityPct);
  vAddNumber(strJson, "p", stCorrected.fPressureHpa);
}

static void vAddRain(String &strJson) {
  const TRainTest stTest = stRainGetTest();
  const bool bOk = !g_stErrors.bRain;
  vAddBool(strJson, "rain", bOk);
  vAddText(strJson, "rainVersion", bOk ? strRainFirmwareVersion().c_str() : "no reading");
  vAddNumber(strJson, "rainHours", bOk ? fRainSensorHours() : NAN);
  vAddNumber(strJson, "counter", bOk ? stTest.u32Counter / k_fRainUnitsPerMm : NAN);
  vAddInteger(strJson, "tips", static_cast<long>(stTest.u32Tips));
  vAddInteger(strJson, "testTips", static_cast<long>(stTest.u32TestTips));
  vAddNumber(strJson, "testMm", stTest.fTestSensorMm);
  vAddNumber(strJson, "factor", g_stSettings.fRainFactor);
}

static void vHandleData() {
  String strJson = "{";
  strJson.reserve(1024);
  vAddText(strJson, "token", szWebToken());
  vAddState(strJson);
  vAddWind(strJson);
  vAddClimate(strJson);
  vAddRain(strJson);
  strJson += "}";
  vWebSendJson(strJson);
}

// ---- Buttons ----

// strExtra holds more JSON values, each starting with a comma.
static void vReply(bool bOk, const String &strMessage, const String &strExtra = "") {
  String strJson = "{";
  vAddBool(strJson, "ok", bOk);
  vAddText(strJson, "message", strMessage.c_str());
  vWebSendJson(strJson + strExtra + "}");
}

static String strOldAndNew(const String &strOld, const String &strNew) {
  String strJson = "{\"\":0"; // gives the first value its comma
  vAddText(strJson, "old", strOld.c_str());
  vAddText(strJson, "new", strNew.c_str());
  return strJson.substring(5);
}

static bool bArgNumber(const char *szName, double dMin, double dMax, float &fValue) {
  double dValue = 0.0;
  if (!bParseDecimal(s_pServer->arg(szName).c_str(), dMin, dMax, dValue)) {
    return false;
  }
  fValue = static_cast<float>(dValue);
  return true;
}

// Shows the old and the new value. Nothing is saved before the "apply" button.
static void vPropose(const char *szKey, float fValue) {
  const TSettingInfo &stInfo = *pstFindSetting(szKey);
  TSettings stNew = g_stSettings;
  char szNew[k_nSettingTextMax];
  snprintf(szNew, sizeof(szNew), "%.3f", static_cast<double>(fValue));
  if (!bSettingFromText(stInfo, szNew, stNew)) {
    vReply(false, String("The result, ") + szNew +
                      ", is outside the allowed range. Check the value and the sensor.");
    return;
  }
  char szOld[k_nSettingTextMax];
  vSettingToText(stInfo, g_stSettings, szOld, sizeof(szOld));
  String strJson = strOldAndNew(szOld, szNew);
  vAddText(strJson, "key", stInfo.szKey);
  vAddText(strJson, "label", stInfo.szLabel);
  vAddText(strJson, "unit", stInfo.szUnit);
  vReply(true, "Please confirm.", strJson);
}

static void vCalculateWind(const String &strWhat) {
  if (!bMaintenance()) {
    vReply(false, "Start maintenance mode first.");
    return;
  }
  if (strWhat == "wind_zero") {
    const CSteadySampler &oZero = oWindZero();
    if (oZero.eGetState() != CSteadySampler::EState::Steady) {
      vReply(false, "Measure first, with the cups held still.");
    } else if (oZero.fGetAverage() > k_fMaxCalmVolts) {
      vReply(false, "More than 1.5 V: the cups are turning, or the wiring is wrong.");
    } else {
      vPropose("w_vmin", max(oZero.fGetAverage(), 0.0f));
    }
    return;
  }
  float fKnown = 0.0f;
  float fVolts = NAN;
  if (!bArgNumber("value", 0, 360, fKnown)) {
    vReply(false, "Choose the direction.");
    return;
  }
  bReadAdcVolts(k_u8ChannelWindDirection, fVolts);
  const float fSensor = fReadSensorDirection(fVolts);
  if (!isfinite(fSensor)) {
    vReply(false, "The wind direction sensor gives no valid reading.");
    return;
  }
  vPropose("d_offset", fDirectionOffset(fKnown, fSensor));
}

static void vCalculateClimate(const String &strWhat) {
  const TRawClimate stRaw = stSensorsReadRaw();
  float fKnown = 0.0f;
  float fOffset = NAN;
  const char *szKey = "";
  bool bValid = false;
  if (strWhat == "temperature") {
    szKey = "t_offset";
    bValid = bArgNumber("value", -60, 80, fKnown);
    fOffset = fKnown - stRaw.fTemperatureC;
  } else if (strWhat == "humidity") {
    szKey = "h_offset";
    bValid = bArgNumber("value", 0, 100, fKnown);
    fOffset = fKnown - stRaw.fHumidityPct;
  } else {
    szKey = "p_offset";
    bValid = bArgNumber("value", 850, 1100, fKnown);
    fOffset = fPressureOffset(fKnown, stRaw.fPressureHpa, g_stSettings.fAltitudeM);
  }
  if (!bValid) {
    vReply(false, "Enter the value of your instrument as a number.");
  } else if (!isfinite(fOffset)) {
    vReply(false, "The sensor gives no reading.");
  } else {
    vPropose(szKey, fOffset);
  }
}

// Ends the guided rain gauge test. Changes nothing, but may propose a new multiplier.
static void vRainTestResult() {
  const bool bWater = s_pServer->arg("how") == "water";
  float fValue = 0.0f;
  float fFunnelCm2 = 0.0f;
  if (!bMaintenance()) {
    vReply(false, "Maintenance mode has ended. Please start the test again.");
    return;
  }
  if (!bArgNumber("value", 1, 100000, fValue) ||
      (bWater && !bArgNumber("area", 1, 10000, fFunnelCm2))) {
    vReply(false, bWater ? "Enter the millilitres and the funnel opening as numbers."
                         : "Enter how many tips you made.");
    return;
  }
  vRainSave(); // takes a last sample
  const TRainTest stTest = stRainGetTest();
  const bool bSensorOk = !g_stErrors.bRain;
  const float fMeasuredMm = stTest.fTestSensorMm * g_stSettings.fRainFactor;
  const float fExpectedMm = bWater ? fWaterTestExpectedMm(fValue, fFunnelCm2) : 0.0f;
  const ERainTest eResult =
      bWater ? eCheckWater(bSensorOk, fExpectedMm, fMeasuredMm, stTest.u32TestTips)
             : eCheckTips(bSensorOk, static_cast<uint32_t>(lroundf(fValue)), stTest.u32TestTips);

  char szNumbers[96];
  if (bWater) {
    snprintf(szNumbers, sizeof(szNumbers), "Expected %.1f mm, measured %.1f mm (%lu tips).",
             static_cast<double>(fExpectedMm), static_cast<double>(fMeasuredMm),
             static_cast<unsigned long>(stTest.u32TestTips));
  } else {
    snprintf(szNumbers, sizeof(szNumbers), "You made %ld tips, the station counted %lu.",
             lroundf(fValue), static_cast<unsigned long>(stTest.u32TestTips));
  }
  const char *szAdvice = "";
  switch (eResult) {
  case ERainTest::Passed: break;
  case ERainTest::NoSensor:
    szAdvice = "The rain sensor does not respond. Check its cable and power.";
    break;
  case ERainTest::NoTips:
    szAdvice = "The sensor responds, but counted nothing. Check that the bucket moves freely, "
               "that its magnet is in place and that the gauge's cable is plugged in.";
    break;
  case ERainTest::TooFew:
    szAdvice = bWater ? "Pour more slowly, and check that the funnel is clean, the gauge is level "
                        "and the funnel opening is right."
                      : "Tip all the way to each side, and check that the bucket moves freely.";
    break;
  case ERainTest::TooMany:
    szAdvice = bWater ? "Check the millilitres and the funnel opening."
                      : "The bucket may bounce. Tip it gently, and count each side as one tip.";
    break;
  }
  String strJson;
  vAddBool(strJson, "passed", eResult == ERainTest::Passed);
  vAddText(strJson, "numbers", szNumbers);
  float fFactor = 1.0f;
  if (bWater && bSensorOk &&
      bWaterTestFactor(fExpectedMm, stTest.fTestSensorMm, stTest.u32TestTips, fFactor)) {
    TSettings stNew = g_stSettings;
    char szNew[k_nSettingTextMax];
    char szOld[k_nSettingTextMax];
    const TSettingInfo &stInfo = *pstFindSetting("r_factor");
    snprintf(szNew, sizeof(szNew), "%.3f", static_cast<double>(fFactor));
    vSettingToText(stInfo, g_stSettings, szOld, sizeof(szOld));
    if (bSettingFromText(stInfo, szNew, stNew)) { // not when it is far outside the usual range
      vAddText(strJson, "factorOld", szOld);
      vAddText(strJson, "factorNew", szNew);
    }
  }
  vReply(true, szAdvice, strJson);
}

// "All" needs a word that nobody sends by accident.
static void vRainReset() {
  const String strWhat = s_pServer->arg("what");
  if (bMaintenance()) {
    vReply(false, "End maintenance mode first.");
    return;
  }
  const bool bAll = strWhat == "all";
  if ((!bAll && strWhat != "today") || (bAll && s_pServer->arg("confirm") != "RESET")) {
    vReply(false, "Nothing was reset.");
    return;
  }
  const char *szProblem = bAll ? szRainResetAll() : szRainResetToday();
  vReply(szProblem == nullptr, szProblem != nullptr ? szProblem
                               : bAll               ? "All rain data is reset."
                                                    : "Today's rain is reset.");
}

static void vCalculate() {
  const String strWhat = s_pServer->arg("what");
  if (strWhat == "wind_zero" || strWhat == "direction") {
    vCalculateWind(strWhat);
  } else if (strWhat == "temperature" || strWhat == "humidity" || strWhat == "pressure") {
    vCalculateClimate(strWhat);
  } else {
    vReply(false, "Unknown calibration.");
  }
}

// Saves the settings and uses them at once. Replies only if that fails.
static bool bStore(const TSettings &stNew) {
  if (!bSettingsSave(stNew)) {
    vReply(false, "The station could not store the value. Please try again.");
    return false;
  }
  g_stSettings = stNew;
  return true;
}

// For example: 1-5 V = 0-30 m/s (now 12.3 km/h)
static String strWindRange(const TSettings &stSettings, float fVolts) {
  const float fSpeed = fWindSpeedFrom(fVolts, stSettings);
  char szSpeed[24] = "no reading";
  if (isfinite(fSpeed)) {
    snprintf(szSpeed, sizeof(szSpeed), "now %.1f km/h", static_cast<double>(fSpeed));
  }
  char szText[96];
  snprintf(szText, sizeof(szText), "%.4g-%.4g V = 0-%.4g m/s (%s)",
           static_cast<double>(stSettings.fWindVoltsMin),
           static_cast<double>(stSettings.fWindVoltsMax),
           static_cast<double>(stSettings.fWindSpeedMaxMps), szSpeed);
  return szText;
}

// The three values belong together, so they are checked and saved as one.
static void vWindRange(bool bSave) {
  TSettings stNew = g_stSettings;
  if (const char *szProblem = szWindRangeFromText(s_pServer->arg("min").c_str(),
                                                  s_pServer->arg("max").c_str(),
                                                  s_pServer->arg("speed").c_str(), stNew)) {
    vReply(false, String("Nothing was saved. ") + szProblem);
    return;
  }
  if (!bSave) {
    float fVolts = NAN;
    bReadAdcVolts(k_u8ChannelWindSpeed, fVolts);
    vReply(true, "Please confirm.",
           strOldAndNew(strWindRange(g_stSettings, fVolts), strWindRange(stNew, fVolts)));
    return;
  }
  if (bStore(stNew)) {
    vWindDiscard(); // do not average speeds from two different ranges
    vReply(true, "The wind speed range is saved and in use.");
  }
}

// Saves one calibration value and uses it at once.
static void vApply() {
  static const char *const k_aszKeys[] = {"w_vmin",   "d_offset", "t_offset",
                                          "h_offset", "p_offset", "r_factor",
                                          "a_ads",    "a_sht",    "a_bme"};
  const String strKey = s_pServer->arg("key");
  bool bAllowed = false;
  for (const char *szKey : k_aszKeys) {
    bAllowed |= strKey == szKey;
  }
  TSettings stNew = g_stSettings;
  if (!bAllowed || !bSettingFromText(*pstFindSetting(strKey.c_str()),
                                     s_pServer->arg("value").c_str(), stNew)) {
    vReply(false, "Invalid value. Nothing was saved.");
    return;
  }
  if (const char *szConflict = szSettingsConflict(stNew)) {
    vReply(false, String("Nothing was saved. ") + szConflict);
    return;
  }
  if (strKey == "a_ads") { // whoever chooses a sensor's address has that sensor
    stNew.u32NoWind = 0;
  } else if (strKey == "a_sht") {
    stNew.u32NoClimate = 0;
  } else if (strKey == "a_bme") {
    stNew.u32NoPressure = 0;
  }
  if (!bStore(stNew)) {
    return;
  }
  if (strKey.startsWith("a_")) {
    vSensorsRestart();
    vReply(true, (u8SensorsFailing() & ~k_u8SensorRain) != 0
                     ? "Saved, but at least one sensor does not respond."
                     : "Saved and in use.");
    return;
  }
  vSensorsRefresh();
  vReply(true, "Saved and in use.");
}

// 15 minutes, 1 hour or 4 hours. Without a number, for the rain gauge test, a longer time that
// is already running is kept.
static void vStartMaintenance() {
  const String strMinutes = s_pServer->arg("minutes");
  if (!strMinutes.isEmpty() && strMinutes != "15" && strMinutes != "60" && strMinutes != "240") {
    vReply(false, "Choose how long maintenance takes.");
    return;
  }
  vMaintenanceStart(strMinutes.toInt());
  vReply(true, "Maintenance mode is on. Counting from zero.");
}

static void vHandleAction() {
  if (!bWebTokenValid()) {
    vReply(false, "This page is out of date. Please reload it.");
    return;
  }
  const String strDo = s_pServer->arg("do");
  if (strDo == "switch_on") {
    const bool bOk = bStationSwitchOn();
    vReply(bOk, bOk ? "The station is on." : "The station could not store this. Please try again.");
    return;
  }
  if (strDo == "switch_off") {
    const bool bOk = bStationSwitchOff();
    vReply(bOk, bOk ? "The station is off." : "The station could not store this. Please try again.");
    return;
  }
  // Settings can be changed and rain can be reset while the station is off.
  const bool bNeedsSensors = strDo != "rain_reset" && strDo != "apply" &&
                             !strDo.startsWith("range_");
  if (!bMeasuring() && bNeedsSensors) {
    vReply(false, "The station is off. Switch it on first.");
    return;
  }
  if (strDo == "test_start") {
    vStartMaintenance();
  } else if (strDo == "test_stop") {
    vMaintenanceStop();
    vReply(true, "Maintenance mode is off.");
  } else if (strDo == "check") {
    vSensorsRecheck();
    vReply(true, u8SensorsFailing() != 0 ? "Checked: at least one sensor has an error."
                                   : "Checked: all sensors respond.");
  } else if (strDo == "scan") {
    vI2cScanStart();
    vReply(true, "Scanning.");
  } else if (strDo == "rain_result") {
    vRainTestResult();
  } else if (strDo == "rain_reset") {
    vRainReset();
  } else if (strDo == "zero_start") {
    if (bMaintenance()) {
      vWindZeroStart();
      vReply(true, "Measuring for 10 seconds.");
    } else {
      vReply(false, "Start maintenance mode first.");
    }
  } else if (strDo == "calculate") {
    vCalculate();
  } else if (strDo == "range_check" || strDo == "range_save") {
    vWindRange(strDo == "range_save");
  } else if (strDo == "apply") {
    vApply();
  } else {
    vReply(false, "Unknown action.");
  }
}

static void vHandleDevices() {
  String strJson = "{";
  vAddText(strJson, "token", szWebToken());
  vI2cScanAddJson(strJson);
  vWebSendJson(strJson + "}");
}

void vWebDebugBegin(WebServer &oServer) {
  s_pServer = &oServer;
  vWebOnAdminPage("/debug");
  vWebOnAdminPage("/devices");
  vWebOnAdminData("/debug/data", vHandleData);
  vWebOnAdminData("/api/devices", vHandleDevices);
  vWebOnAdminAction("/debug/action", vHandleAction);
}
