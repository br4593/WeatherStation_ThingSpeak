#include "api_text.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "json_text.h"
#include "station_state.h"

namespace {
// Builds one flat object in a fixed buffer.
class CObject {
public:
  CObject(char *szOut, size_t nSize) : m_szOut(szOut), m_nSize(nSize) {
    m_szOut[0] = '\0';
    vAppend("{");
  }
  void vRaw(const char *szName, const char *szValue) {
    vAppend(m_bFirst ? "\"" : ",\"");
    vAppend(szName);
    vAppend("\":");
    vAppend(szValue);
    m_bFirst = false;
  }
  void vNumber(const char *szName, float fValue, int nDecimals) {
    char szValue[24];
    vApiNumber(fValue, nDecimals, szValue, sizeof(szValue));
    vRaw(szName, szValue);
  }
  void vBool(const char *szName, bool bValue) { vRaw(szName, bValue ? "true" : "false"); }
  void vText(const char *szName, const char *szText) {
    char szValue[80] = "null";
    if (szText[0] != '\0') {
      szValue[0] = '"';
      vJsonEscape(szText, szValue + 1, sizeof(szValue) - 2);
      strcat(szValue, "\"");
    }
    vRaw(szName, szValue);
  }
  void vEnd() { vAppend("}"); }

private:
  void vAppend(const char *szText) {
    const size_t nUsed = strlen(m_szOut);
    snprintf(m_szOut + nUsed, m_nSize - nUsed, "%s", szText);
  }

  char *m_szOut;
  size_t m_nSize;
  bool m_bFirst = true;
};
} // namespace

void vApiNumber(float fValue, int nDecimals, char *szOut, size_t nSize) {
  if (isfinite(fValue)) {
    snprintf(szOut, nSize, "%.*f", nDecimals, static_cast<double>(fValue));
  } else {
    snprintf(szOut, nSize, "null");
  }
}

void vApiReadings(const TApiData &stData, char *szOut, size_t nSize) {
  CObject oJson(szOut, nSize);
  oJson.vText("time", stData.szTime);
  oJson.vNumber("temperature_c", stData.fTemperatureC, 2);
  oJson.vNumber("humidity_percent", stData.fHumidityPct, 1);
  oJson.vNumber("pressure_hpa", stData.fPressureHpa, 2);
  oJson.vNumber("wind_speed_kmh", stData.fWindSpeedKmh, 1);
  oJson.vNumber("wind_direction_deg", stData.fWindDirectionDeg, 0);
  oJson.vNumber("vapour_pressure_deficit_kpa", stData.fVpdKpa, 3);
  oJson.vNumber("heat_index_c", stData.fHeatIndexC, 2);
  oJson.vText("temperature_humidity_measured_at", stData.szClimateTime);
  oJson.vText("pressure_measured_at", stData.szPressureTime);
  oJson.vText("wind_measured_at", stData.szWindTime);
  oJson.vEnd();
}

void vApiRain(const TApiData &stData, char *szOut, size_t nSize) {
  CObject oJson(szOut, nSize);
  oJson.vText("time", stData.szTime);
  oJson.vNumber("rain_last_hour_mm", stData.fLastHour, 2);
  oJson.vNumber("rain_last_24h_mm", stData.fLastDay, 2);
  oJson.vNumber("rain_today_mm", stData.fToday, 2);
  oJson.vNumber("rain_yesterday_mm", stData.fYesterday, 2);
  oJson.vNumber("rain_this_week_mm", stData.fWeek, 2);
  oJson.vNumber("rain_last_week_mm", stData.fLastWeek, 2);
  oJson.vNumber("rain_this_month_mm", stData.fMonth, 2);
  oJson.vNumber("rain_last_month_mm", stData.fLastMonth, 2);
  oJson.vNumber("rain_this_year_mm", stData.fYear, 2);
  oJson.vNumber("rain_last_year_mm", stData.fLastYear, 2);
  oJson.vText("rain_measured_at", stData.szRainTime);
  oJson.vEnd();
}

void vApiStatus(const TApiData &stData, char *szOut, size_t nSize) {
  char szAge[16] = "null";
  if (stData.nUploadAgeS >= 0) {
    snprintf(szAge, sizeof(szAge), "%ld", stData.nUploadAgeS);
  }
  CObject oJson(szOut, nSize);
  oJson.vText("time", stData.szTime);
  oJson.vText("version", stData.szVersion);
  oJson.vText("state", stData.szState);
  oJson.vText("state_reason", stData.szStateReason);
  oJson.vText("state_since", stData.szStateSince);
  const auto vSensor = [&](const char *szName, uint8_t u8Sensor) {
    oJson.vRaw(szName, !(stData.u8Checked & u8Sensor)  ? "null"
                       : stData.u8Failing & u8Sensor ? "false"
                                                     : "true");
  };
  vSensor("wind_sensors_ok", k_u8SensorWind);
  vSensor("temperature_humidity_sensor_ok", k_u8SensorClimate);
  vSensor("pressure_sensor_ok", k_u8SensorPressure);
  vSensor("rain_sensor_ok", k_u8SensorRain);
  oJson.vBool("test_mode", stData.bTestMode);
  oJson.vRaw("last_upload_age_s", szAge);
  oJson.vEnd();
}

void vApiAll(const TApiData &stData, char *szOut, size_t nSize) {
  char szPart[k_nApiTextMax / 2];
  CObject oJson(szOut, nSize);
  vApiReadings(stData, szPart, sizeof(szPart));
  oJson.vRaw("readings", szPart);
  vApiRain(stData, szPart, sizeof(szPart));
  oJson.vRaw("rain", szPart);
  vApiStatus(stData, szPart, sizeof(szPart));
  oJson.vRaw("status", szPart);
  oJson.vEnd();
}
