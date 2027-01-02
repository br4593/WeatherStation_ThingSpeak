#include "web_api.h"

#include <api_text.h>
#include <station_logic.h>
#include <time.h>

#include "history_log.h"
#include "local_clock.h"
#include "rain.h"
#include "settings.h"
#include "station.h"
#include "station_mode.h"
#include "uploader.h"
#include "version.h"
#include "web_auth.h"
#include "wind.h"

static WebServer *s_pServer = nullptr;

// For example 2027-02-18T14:32:05+02:00. Epoch 0 gives "".
static void vIsoTime(uint32_t u32Epoch, char (&szText)[32]) {
  const time_t nTime = static_cast<time_t>(u32Epoch);
  struct tm stTime;
  szText[0] = '\0';
  if (u32Epoch == 0 || localtime_r(&nTime, &stTime) == nullptr) {
    return;
  }
  const size_t nLength = strftime(szText, sizeof(szText) - 1, "%Y-%m-%dT%H:%M:%S%z", &stTime);
  if (nLength >= 2) { // strftime writes +0200
    memmove(szText + nLength - 1, szText + nLength - 2, 3);
    szText[nLength - 2] = ':';
  }
}

// Uses only the latest stored readings, so requests cannot load the sensors.
static void vSend(void (*pWrite)(const TApiData &, char *, size_t)) {
  TReadings &stNow = g_stReadings;
  const TRainReport stRain = stRainGetReport();
  const auto fRain = [&stRain](float fMm) { return stRain.bTimeKnown ? fMm : NAN; };
  char szTime[32];
  TLocalTime stLocal;
  vIsoTime(bGetLocalTime(stLocal) ? stLocal.u32Epoch : 0, szTime);

  TApiData stData = {};
  stData.szTime = szTime;
  stData.szVersion = k_szVersion;
  char szSince[32];
  vIsoTime(u32StationSince(), szSince);
  const String strReason = strStationReason();
  stData.szState = szStationState(eStationState());
  stData.szStateReason = strReason.c_str();
  stData.szStateSince = szSince;
  stData.u8Checked = bMeasuring() ? u8SensorsFitted() : 0;
  stData.u8Failing = u8SensorsFailing();
  stData.bTestMode = bMaintenance();
  stData.fTemperatureC = g_stErrors.bSht31 ? NAN : stNow.fTemperatureC;
  stData.fHumidityPct = g_stErrors.bSht31 ? NAN : stNow.fHumidityPct;
  stData.fPressureHpa = g_stErrors.bBme280 ? NAN : stNow.fPressureHpa;
  stData.fWindSpeedKmh = fWindSpeedFrom(stNow.fWindSpeedVolts, g_stSettings);
  stData.fWindDirectionDeg = fWindDirectionFrom(stNow.fWindDirectionVolts, g_stSettings);
  const bool bClimate = isfinite(stData.fTemperatureC) && isfinite(stData.fHumidityPct);
  stData.fVpdKpa =
      bClimate ? fVapourPressureDeficit(stData.fTemperatureC, stData.fHumidityPct) : NAN;
  stData.fHeatIndexC = bClimate ? fHeatIndexC(stData.fTemperatureC, stData.fHumidityPct) : NAN;
  // A value that is missing now has no time either.
  const auto vTime = [](bool bValid, CMeasureTime &oTime, char (&szText)[32]) {
    vIsoTime(bValid ? u32MeasuredEpoch(oTime) : 0, szText);
  };
  char szClimate[32];
  char szPressure[32];
  char szWind[32];
  char szRain[32];
  vTime(isfinite(stData.fTemperatureC) || isfinite(stData.fHumidityPct), stNow.oClimateTime,
        szClimate);
  vTime(isfinite(stData.fPressureHpa), stNow.oPressureTime, szPressure);
  vTime(isfinite(stData.fWindSpeedKmh) || isfinite(stData.fWindDirectionDeg), stNow.oWindTime,
        szWind);
  vTime(stRain.bTimeKnown, stNow.oRainTime, szRain); // the totals stay when the gauge fails
  stData.szClimateTime = szClimate;
  stData.szPressureTime = szPressure;
  stData.szWindTime = szWind;
  stData.szRainTime = szRain;
  stData.fLastHour = fRain(stRain.fLastHour);
  stData.fLastDay = fRain(stRain.fLastDay);
  stData.fToday = fRain(stRain.fToday);
  stData.fYesterday = fRain(stRain.fYesterday);
  stData.fWeek = fRain(stRain.fWeek);
  stData.fLastWeek = fRain(stRain.fLastWeek);
  stData.fMonth = fRain(stRain.fMonth);
  stData.fLastMonth = fRain(stRain.fLastMonth);
  stData.fYear = fRain(stRain.fYear);
  stData.fLastYear = fRain(stRain.fLastYear);
  stData.nUploadAgeS = u32LastUploadOkMs() == 0
                           ? -1
                           : static_cast<long>((millis() - u32LastUploadOkMs()) / 1000);
  static char s_szText[k_nApiTextMax]; // too large for the stack
  pWrite(stData, s_szText, sizeof(s_szText));
  vWebSendJson(s_szText);
}

// Sent in pieces, so the whole list never has to fit in memory. Starts at the first point.
static void vHandleHistory() {
  static const int k_anDecimals[k_nHistoryValues] = {1, 1, 1, 1, 1, 0, 2};
  const THistory &stHistory = stHistoryLog();
  s_pServer->sendHeader("Cache-Control", "no-store");
  s_pServer->setContentLength(CONTENT_LENGTH_UNKNOWN);
  s_pServer->send(200, "application/json", "");
  String strPart = "{\"step_s\":600,\"fields\":[\"time_unix\",\"temperature_c\",\"humidity_percent\","
                   "\"pressure_hpa\",\"wind_speed_kmh\",\"wind_gust_kmh\",\"wind_direction_deg\","
                   "\"rain_mm\"],\"points\":[";
  bool bFirst = true;
  const uint32_t u32Last = stHistory.u32LastStep;
  for (uint32_t i = u32Last < k_nHistoryPoints ? k_nHistoryPoints : 0; i < k_nHistoryPoints; i++) {
    const uint32_t u32Step = u32Last - (k_nHistoryPoints - 1) + i;
    String strPoint;
    bool bAny = false;
    for (size_t j = 0; j < k_nHistoryValues; j++) {
      const float fValue = fHistoryGet(stHistory, u32Step, static_cast<EHistory>(j));
      char szValue[24];
      vApiNumber(fValue, k_anDecimals[j], szValue, sizeof(szValue));
      bAny |= isfinite(fValue);
      strPoint += ",";
      strPoint += szValue;
    }
    if (bFirst && !bAny) {
      continue; // nothing recorded yet
    }
    strPart += bFirst ? "[" : ",[";
    strPart += String(u32Step * k_u32HistoryStepS) + strPoint + "]";
    bFirst = false;
    if (strPart.length() > 1000) {
      s_pServer->sendContent(strPart);
      strPart = "";
    }
  }
  s_pServer->sendContent(strPart + "]}");
  s_pServer->sendContent("");
}

void vWebApiBegin(WebServer &oServer) {
  s_pServer = &oServer;
  vWebOnPublic("/api/v1/readings", []() { vSend(vApiReadings); });
  vWebOnPublic("/api/v1/rain", []() { vSend(vApiRain); });
  vWebOnPublic("/api/v1/status", []() { vSend(vApiStatus); });
  vWebOnPublic("/api/v1/all", []() { vSend(vApiAll); });
  vWebOnPublic("/api/v1/history", vHandleHistory);
}
