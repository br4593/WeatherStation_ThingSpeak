#include "web_json.h"

#include <json_text.h>

#include "station_mode.h"

void vAddJson(String &strJson, const char *szName, const char *szValue) {
  strJson += strJson.endsWith("{") ? "\"" : ",\"";
  strJson += szName;
  strJson += "\":";
  strJson += szValue;
}

void vAddNumber(String &strJson, const char *szName, float fValue) {
  char szValue[24] = "null";
  if (isfinite(fValue)) {
    snprintf(szValue, sizeof(szValue), "%.4f", static_cast<double>(fValue));
  }
  vAddJson(strJson, szName, szValue);
}

void vAddInteger(String &strJson, const char *szName, long nValue) {
  char szValue[16];
  snprintf(szValue, sizeof(szValue), "%ld", nValue);
  vAddJson(strJson, szName, szValue);
}

void vAddBool(String &strJson, const char *szName, bool bValue) {
  vAddJson(strJson, szName, bValue ? "true" : "false");
}

void vAddText(String &strJson, const char *szName, const char *szText) {
  char szEscaped[512];
  vJsonEscape(szText, szEscaped, sizeof(szEscaped));
  vAddJson(strJson, szName, (String("\"") + szEscaped + "\"").c_str());
}

void vAddState(String &strJson) {
  vAddInteger(strJson, "state", static_cast<long>(eStationState()));
  vAddInteger(strJson, "why", u8StationFailing());
  vAddInteger(strJson, "fitted", u8SensorsFitted());
  vAddInteger(strJson, "since", static_cast<long>(u32StationSince()));
  vAddInteger(strJson, "test", static_cast<long>(u32MaintenanceSecondsLeft()));
}
