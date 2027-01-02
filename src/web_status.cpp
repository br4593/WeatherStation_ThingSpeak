#include "web_status.h"

#include <WiFi.h>
#include <station_logic.h>

#include "local_clock.h"
#include "network.h"
#include "rain.h"
#include "rain_log.h"
#include "settings.h"
#include "station.h"
#include "station_health.h"
#include "station_mode.h"
#include "uploader.h"
#include "version.h"
#include "web_auth.h"
#include "web_json.h"
#include "wind.h"

static void vAddRain(String &strJson) {
  const TRainReport stRain = stRainGetReport();
  vAddBool(strJson, "rainTime", stRain.bTimeKnown);
  const struct {
    const char *szName;
    float fMm;
  } astTotals[] = {
      {"rHour", stRain.fLastHour},  {"r24", stRain.fLastDay},         {"rDay", stRain.fToday},
      {"rDay1", stRain.fYesterday}, {"rWeek", stRain.fWeek},          {"rWeek1", stRain.fLastWeek},
      {"rMonth", stRain.fMonth},    {"rMonth1", stRain.fLastMonth},   {"rYear", stRain.fYear},
      {"rYear1", stRain.fLastYear}, {"rPeriod", stRain.fPeriod},
      {"rPeriod1", stRain.fLastPeriod}};
  for (const auto &stTotal : astTotals) {
    vAddNumber(strJson, stTotal.szName, stRain.bTimeKnown ? stTotal.fMm : NAN);
  }
  vAddInteger(strJson, "periodMin", static_cast<long>(g_stSettings.u32RainPeriodMinutes));
}

// Public. Uses only the latest stored readings, so visitors cannot load the sensors.
static void vHandleStatus() {
  TReadings stNow = g_stReadings;
  if (g_stErrors.bSht31) { // do not show an old value as if it were current
    stNow.fTemperatureC = stNow.fHumidityPct = NAN;
  }
  if (g_stErrors.bBme280) {
    stNow.fPressureHpa = NAN;
  }
  String strJson = "{";
  strJson.reserve(1024);
  vAddText(strJson, "version", k_szVersion);
  vAddText(strJson, "built", k_szBuildDate);
  vAddState(strJson);
  vAddInteger(strJson, "wifi", oWifiSignal().u8GetLevel()); // the level only, no details
  TLocalTime stLocal;
  const bool bTime = bGetLocalTime(stLocal);
  vAddText(strJson, "time", bTime ? strLocalTime().c_str() : "");
  vAddInteger(strJson, "epoch", bTime ? static_cast<long>(stLocal.u32Epoch) : 0);
  char szUnits[32];
  snprintf(szUnits, sizeof(szUnits), "[%u,%u,%u,%u]",
           static_cast<unsigned>(g_stSettings.u32UnitTemperature),
           static_cast<unsigned>(g_stSettings.u32UnitWind),
           static_cast<unsigned>(g_stSettings.u32UnitPressure),
           static_cast<unsigned>(g_stSettings.u32UnitRain));
  vAddJson(strJson, "units", szUnits);

  vAddBool(strJson, "ads", !g_stErrors.bAds1115);
  vAddBool(strJson, "sht", !g_stErrors.bSht31);
  vAddBool(strJson, "bme", !g_stErrors.bBme280);
  vAddBool(strJson, "rain", !g_stErrors.bRain);
  vAddNumber(strJson, "t", stNow.fTemperatureC);
  vAddNumber(strJson, "h", stNow.fHumidityPct);
  vAddNumber(strJson, "p", stNow.fPressureHpa);
  const bool bClimate = isfinite(stNow.fTemperatureC) && isfinite(stNow.fHumidityPct);
  vAddNumber(strJson, "vpd",
             bClimate ? fVapourPressureDeficit(stNow.fTemperatureC, stNow.fHumidityPct) : NAN);
  vAddNumber(strJson, "heat",
             bClimate ? fHeatIndexC(stNow.fTemperatureC, stNow.fHumidityPct) : NAN);
  vAddNumber(strJson, "speed", fWindSpeedFrom(stNow.fWindSpeedVolts, g_stSettings));
  vAddNumber(strJson, "dir", fWindDirectionFrom(stNow.fWindDirectionVolts, g_stSettings));
  vAddRain(strJson);

  vAddBool(strJson, "uploads", bUploadConfigured());
  vAddInteger(strJson, "uploadAge",
              u32LastUploadOkMs() == 0
                  ? -1L
                  : static_cast<long>((millis() - u32LastUploadOkMs()) / 1000));
  strJson += "}";
  vWebSendJson(strJson);
}

// Newest first: [start, duration in ms, result, status, 1 = rain log]
static void vAddUploads(String &strJson) {
  const TUploadLog &stLog = stUploadLog();
  vAddInteger(strJson, "upTotal", static_cast<long>(stLog.u32Total));
  vAddInteger(strJson, "upFailed", static_cast<long>(stLog.u32Failed));
  vAddInteger(strJson, "upTimeouts", static_cast<long>(stLog.u32Timeouts));
  vAddInteger(strJson, "upLongest", static_cast<long>(stLog.u32LongestMs));
  vAddInteger(strJson, "upStatus", nLastUploadStatus());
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
  vAddJson(strJson, "log", strList.c_str());
}

static void vAddRainLog(String &strJson) {
  static TRainEntry s_astEntries[CRainQueue::k_nBlockEntries]; // too large for the stack
  const bool bAny = oRainLog().u32GetCount() > 0 && oRainLog().nPeek(s_astEntries) > 0;
  vAddBool(strJson, "logReady", bRainLogReady());
  vAddInteger(strJson, "logCount", static_cast<long>(oRainLog().u32GetCount()));
  vAddInteger(strJson, "logOldest", bAny ? static_cast<long>(s_astEntries[0].u32EndEpoch) : 0);
  vAddInteger(strJson, "logStatus", nLastLogStatus());
}

// Newest first: [time, state, sensors that caused it]
static void vAddStates(String &strJson) {
  String strList = "[";
  for (uint32_t i = 0; const TStateChange *pstChange = pstStateLogGet(stStateLog(), i); i++) {
    char szItem[32];
    snprintf(szItem, sizeof(szItem), "%s[%lu,%u,%u]", i > 0 ? "," : "",
             static_cast<unsigned long>(pstChange->u32Epoch),
             static_cast<unsigned>(pstChange->eState), static_cast<unsigned>(pstChange->u8Failing));
    strList += szItem;
  }
  vAddJson(strJson, "states", (strList + "]").c_str());
}

// Newest first. "days": [date, wind, climate, pressure, rain, wrong jumps], "restarts":
// [time, reason], "reasons": [count, reason]
static void vAddHealth(String &strJson) {
  const THealthLog &stLog = stHealthLog();
  char szItem[96];
  String strList = "[";
  for (uint32_t i = 0; const THealthDay *pstDay = pstHealthDay(stLog, i); i++) {
    snprintf(szItem, sizeof(szItem), "%s[%lu,%u,%u,%u,%u,%u]", i > 0 ? "," : "",
             static_cast<unsigned long>(pstDay->u32Date), pstDay->au16Counts[0],
             pstDay->au16Counts[1], pstDay->au16Counts[2], pstDay->au16Counts[3],
             pstDay->au16Counts[4]);
    strList += szItem;
  }
  vAddJson(strJson, "days", (strList + "]").c_str());
  strList = "[";
  for (uint32_t i = 0; const TRestart *pstRestart = pstHealthRestart(stLog, i); i++) {
    snprintf(szItem, sizeof(szItem), "%s[%lu,\"%s\"]", i > 0 ? "," : "",
             static_cast<unsigned long>(pstRestart->u32Epoch),
             szRestartText(pstRestart->eReason));
    strList += szItem;
  }
  vAddJson(strJson, "restarts", (strList + "]").c_str());
  strList = "[";
  for (size_t i = 0; i < k_nRestartReasons; i++) {
    if (stLog.au16Reasons[i] != 0) {
      snprintf(szItem, sizeof(szItem), "%s[%u,\"%s\"]", strList.length() > 1 ? "," : "",
               stLog.au16Reasons[i], szRestartText(static_cast<ERestart>(i)));
      strList += szItem;
    }
  }
  vAddJson(strJson, "reasons", (strList + "]").c_str());
  vAddInteger(strJson, "reasonsSince", static_cast<long>(stLog.u32Since));
}

static void vHandleSystem() {
  String strJson = "{";
  strJson.reserve(4096);
  vAddText(strJson, "version", k_szVersion);
  vAddText(strJson, "built", k_szBuildDate);
  vAddText(strJson, "build", k_szBuild);
  vAddInteger(strJson, "uptime", static_cast<long>(millis() / 1000));
  vAddText(strJson, "restart", szRestartText(eRestartReason()));
  vAddInteger(strJson, "heap", static_cast<long>(ESP.getFreeHeap()));
  vAddInteger(strJson, "heapMin", static_cast<long>(ESP.getMinFreeHeap()));
  vAddText(strJson, "ssid", WiFi.SSID().c_str());
  vAddInteger(strJson, "rssi", oWifiSignal().nGetDbm());
  vAddInteger(strJson, "rssiMin", oWifiSignal().nGetWeakest());
  vAddInteger(strJson, "rssiMax", oWifiSignal().nGetStrongest());
  vAddText(strJson, "ip", WiFi.localIP().toString().c_str());
  vAddText(strJson, "host", k_szStationHostName);
  vAddText(strJson, "time", strLocalTime().c_str());
  vAddState(strJson);
  vAddStates(strJson);
  vAddHealth(strJson);
  vAddUploads(strJson);
  vAddRainLog(strJson);
  strJson += "}";
  vWebSendJson(strJson);
}

void vWebStatusBegin() {
  vWebOnPublic("/", vWebSendPage);
  vWebOnPublic("/sensors", vWebSendPage);
  vWebOnPublic("/components", vWebSendPage);
  vWebOnPublic("/api/status", vHandleStatus);
  vWebOnAdminPage("/system");
  vWebOnAdminData("/api/system", vHandleSystem);
}
