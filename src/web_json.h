#ifndef WEB_JSON_H
#define WEB_JSON_H

#include <Arduino.h>

// Builds a JSON object: start with "{", add the values, then end with "}".
void vAddJson(String &strJson, const char *szName, const char *szValue); // already JSON
void vAddNumber(String &strJson, const char *szName, float fValue);      // NAN becomes null
void vAddInteger(String &strJson, const char *szName, long nValue);
void vAddBool(String &strJson, const char *szName, bool bValue);
void vAddText(String &strJson, const char *szName, const char *szText);
// The state of the station and of its sensors, which several pages show
void vAddState(String &strJson);

#endif // WEB_JSON_H
