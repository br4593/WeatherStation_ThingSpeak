#include "web_debug.h"

#include <calibration.h>
#include <station_logic.h>

#include "config.h"
#include "i2c_bus.h"
#include "rain.h"
#include "rain_log.h"
#include "sensors.h"
#include "settings.h"
#include "station.h"
#include "test_mode.h"
#include "uploader.h"
#include "web_auth.h"
#include "web_debug_page.h"
#include "wind.h"

static constexpr float k_fMaxCalmVolts = 1.5f;
static constexpr uint32_t k_u32ScanLimitMs = 3000; // a stuck bus answers slowly

static WebServer *s_pServer = nullptr;

static void vHandlePage() {
  if (!bWebAuthorized()) {
    return;
  }
  s_pServer->sendHeader("Cache-Control", "no-store");
  s_pServer->sendHeader("X-Frame-Options", "DENY");
  s_pServer->setContentLength(CONTENT_LENGTH_UNKNOWN);
  s_pServer->send(200, "text/html", "");
  s_pServer->sendContent_P(k_szDebugPageStart);
  s_pServer->sendContent(szWebToken());
  s_pServer->sendContent_P(k_szDebugPageEnd);
  s_pServer->sendContent("");
}

// ---- Live values ----

static void vAddJson(String &strJson, const char *szName, const char *szValue) {
  strJson += strJson.length() > 1 ? ",\"" : "\"";
  strJson += szName;
  strJson += "\":";
  strJson += szValue;
}

static void vAddNumber(String &strJson, const char *szName, float fValue) {
  char szValue[24] = "null"; // no reading
  if (isfinite(fValue)) {
    snprintf(szValue, sizeof(szValue), "%.4f", static_cast<double>(fValue));
  }
  vAddJson(strJson, szName, szValue);
}

static void vAddInteger(String &strJson, const char *szName, long nValue) {
  char szValue[16];
  snprintf(szValue, sizeof(szValue), "%ld", nValue);
  vAddJson(strJson, szName, szValue);
}

static void vAddBool(String &strJson, const char *szName, bool bValue) {
  vAddJson(strJson, szName, bValue ? "true" : "false");
}

// Keeps only characters that are safe in JSON and HTML.
static void vAddText(String &strJson, const char *szName, const char *szText) {
  String strValue = "\"";
  for (; *szText != '\0'; szText++) {
    if (isalnum(static_cast<unsigned char>(*szText)) || strchr(" .-_", *szText) != nullptr) {
      strValue += *szText;
    }
  }
  strValue += "\"";
  vAddJson(strJson, szName, strValue.c_str());
}

static float fReadSensorDirection(float fVolts) {
  int nDegrees = 0;
  return bVoltsToWindDirection(fVolts, g_stSettings.fDirectionVoltsMax, nDegrees)
             ? static_cast<float>(nDegrees)
             : NAN;
}

static float fWindSpeed(float fVolts, const TSettings &stSettings) {
  return isfinite(fVolts) ? fVoltsToWindSpeedKmph(fVolts, stSettings.fWindVoltsMin,
                                                  stSettings.fWindVoltsMax,
                                                  stSettings.fWindSpeedMaxMps)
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
  vAddNumber(strJson, "speed", fWindSpeed(fSpeedVolts, g_stSettings));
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

static void vAddLog(String &strJson) {
  static TRainEntry s_astEntries[CRainQueue::k_nBlockEntries]; // too large for the stack
  const bool bAny = oRainLog().u32GetCount() > 0 && oRainLog().nPeek(s_astEntries) > 0;
  vAddBool(strJson, "logReady", bRainLogReady());
  vAddInteger(strJson, "logCount", static_cast<long>(oRainLog().u32GetCount()));
  vAddInteger(strJson, "logOldest", bAny ? static_cast<long>(s_astEntries[0].u32EndEpoch) : 0);
  vAddInteger(strJson, "logStatus", nLastLogStatus());
}

// Newest first: [start, duration in ms, result, status, 1 = rain log]
static void vAddUploads(String &strJson) {
  const TUploadLog &stLog = stUploadLog();
  vAddInteger(strJson, "upTotal", static_cast<long>(stLog.u32Total));
  vAddInteger(strJson, "upFailed", static_cast<long>(stLog.u32Failed));
  vAddInteger(strJson, "upTimeouts", static_cast<long>(stLog.u32Timeouts));
  vAddInteger(strJson, "upLongest", static_cast<long>(stLog.u32LongestMs));
  String strList = "[";
  for (uint32_t i = 0; const TUploadAttempt *pstAttempt = pstUploadLogGet(stLog, i); i++) {
    char szItem[56];
    snprintf(szItem, sizeof(szItem), "%s[%lu,%lu,%u,%d,%u]", i > 0 ? "," : "",
             static_cast<unsigned long>(pstAttempt->u32Epoch),
             static_cast<unsigned long>(pstAttempt->u32DurationMs),
             static_cast<unsigned>(pstAttempt->eResult), pstAttempt->n16Status,
             static_cast<unsigned>(pstAttempt->u8IsRainLog));
    strList += szItem;
  }
  strList += "]";
  vAddJson(strJson, "uploads", strList.c_str());
}

static void vHandleData() {
  if (!bWebAuthorized()) {
    return;
  }
  String strJson = "{";
  strJson.reserve(2048);
  vAddInteger(strJson, "test", static_cast<long>(u32TestSecondsLeft()));
  vAddWind(strJson);
  vAddClimate(strJson);
  vAddRain(strJson);
  vAddLog(strJson);
  vAddUploads(strJson);
  strJson += "}";
  s_pServer->sendHeader("Cache-Control", "no-store");
  s_pServer->send(200, "application/json", strJson);
}

// ---- Buttons ----

static void vReply(bool bOk, const String &strMessage, const String &strExtra = "") {
  s_pServer->send(200, "application/json",
                  String("{\"ok\":") + (bOk ? "true" : "false") + ",\"message\":\"" + strMessage +
                      "\"" + strExtra + "}");
}

static const char *szDeviceName(uint8_t u8Address) {
  if (u8Address == g_stSettings.u32AddressAds1115) {
    return "ADS1115";
  }
  if (u8Address == g_stSettings.u32AddressSht31) {
    return "SHT31";
  }
  if (u8Address == g_stSettings.u32AddressBme280) {
    return "BME280";
  }
  return u8Address == k_u8AddressRain ? "rain sensor" : "unknown";
}

static void vScan() {
  const uint32_t u32StartMs = millis();
  String strFound;
  for (uint8_t u8Address = 0x08; u8Address < 0x78; u8Address++) {
    if (bI2cProbe(u8Address)) {
      char szDevice[32];
      snprintf(szDevice, sizeof(szDevice), "%s0x%02X = %s", strFound.isEmpty() ? "" : ", ",
               u8Address, szDeviceName(u8Address));
      strFound += szDevice;
    }
    if (millis() - u32StartMs > k_u32ScanLimitMs) {
      vReply(false, "The I2C bus does not respond properly. Check SDA, SCL and the power.");
      return;
    }
  }
  vReply(!strFound.isEmpty(), strFound.isEmpty() ? String("No device answered.")
                                                 : "Found: " + strFound);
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
  vReply(true, "Please confirm.",
         String(",\"key\":\"") + szKey + "\",\"label\":\"" + stInfo.szLabel + "\",\"old\":\"" +
             szOld + "\",\"new\":\"" + szNew + "\"");
}

static void vCalculateWind(const String &strWhat) {
  if (!bTestMode()) {
    vReply(false, "Start test mode first.");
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

static void vCalculateRain() {
  float fMillilitres = 0.0f;
  float fFunnelCm2 = 0.0f;
  float fFactor = 1.0f;
  const TRainTest stTest = stRainGetTest();
  if (!bTestMode()) {
    vReply(false, "Start test mode first, then pour the water.");
  } else if (!bArgNumber("value", 1, 100000, fMillilitres) ||
             !bArgNumber("area", 1, 10000, fFunnelCm2)) {
    vReply(false, "Enter the millilitres and the funnel opening as numbers.");
  } else if (!bWaterTestFactor(fWaterTestExpectedMm(fMillilitres, fFunnelCm2),
                               stTest.fTestSensorMm, stTest.u32TestTips, fFactor)) {
    vReply(false, String("Only ") + String(stTest.u32TestTips) +
                      " tips so far. Pour more water: at least 20 tips are needed.");
  } else {
    vPropose("r_factor", fFactor);
  }
}

static void vCalculate() {
  const String strWhat = s_pServer->arg("what");
  if (strWhat == "wind_zero" || strWhat == "direction") {
    vCalculateWind(strWhat);
  } else if (strWhat == "temperature" || strWhat == "humidity" || strWhat == "pressure") {
    vCalculateClimate(strWhat);
  } else if (strWhat == "rain") {
    vCalculateRain();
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
  const float fSpeed = fWindSpeed(fVolts, stSettings);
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
           ",\"old\":\"" + strWindRange(g_stSettings, fVolts) + "\",\"new\":\"" +
               strWindRange(stNew, fVolts) + "\"");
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
                                          "h_offset", "p_offset", "r_factor"};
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
  if (!bStore(stNew)) {
    return;
  }
  vSensorsRefresh();
  vReply(true, "Saved and in use.");
}

static void vHandleAction() {
  if (!bWebAuthorized()) {
    return;
  }
  if (!bWebTokenValid()) {
    vReply(false, "This page is out of date. Please reload it.");
    return;
  }
  const String strDo = s_pServer->arg("do");
  if (strDo == "test_start") {
    vTestModeStart();
    vReply(true, "Test mode is on. Counting from zero.");
  } else if (strDo == "test_stop") {
    vTestModeStop();
    vReply(true, "Test mode is off.");
  } else if (strDo == "check") {
    vSensorsRecheck();
    vReply(true, g_stErrors.bAny() ? "Checked: at least one sensor has an error."
                                   : "Checked: all sensors respond.");
  } else if (strDo == "scan") {
    vScan();
  } else if (strDo == "rain_restart") {
    vRainRestartSensor();
    vReply(!g_stErrors.bRain, g_stErrors.bRain ? "The rain sensor does not respond."
                                               : "The rain sensor restarted.");
  } else if (strDo == "zero_start") {
    if (bTestMode()) {
      vWindZeroStart();
      vReply(true, "Measuring for 10 seconds.");
    } else {
      vReply(false, "Start test mode first.");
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

void vWebDebugBegin(WebServer &oServer) {
  s_pServer = &oServer;
  oServer.on("/debug", HTTP_GET, vHandlePage);
  oServer.on("/debug/data", HTTP_GET, vHandleData);
  oServer.on("/debug/action", HTTP_POST, vHandleAction);
}
