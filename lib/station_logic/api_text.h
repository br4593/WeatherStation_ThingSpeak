#ifndef API_TEXT_H
#define API_TEXT_H

// The answers of the read-only API as JSON text. No hardware access.

#include <stddef.h>
#include <stdint.h>

// Only what everyone on the network may see: no settings, network details or logins.
struct TApiData {
  const char *szTime; // ISO 8601, "" = the clock is not set
  const char *szVersion;
  // When the values were measured, in the same form. "" = no value, or the clock is not set
  const char *szClimateTime;
  const char *szPressureTime;
  const char *szWindTime;
  const char *szRainTime; // the last answer of the rain gauge
  // Readings, NAN = no reading
  float fTemperatureC;
  float fHumidityPct;
  float fPressureHpa;
  float fWindSpeedKmh;
  float fWindDirectionDeg;
  float fVpdKpa;
  float fHeatIndexC;
  // Rain in mm, NAN until the clock is set
  float fLastHour;
  float fLastDay;
  float fToday;
  float fYesterday;
  float fWeek;
  float fLastWeek;
  float fMonth;
  float fLastMonth;
  float fYear;
  float fLastYear;
  // Status
  const char *szState;       // for example "ERR_OPER"
  const char *szStateReason; // "" = nothing to tell
  const char *szStateSince;  // ISO 8601, "" = not known
  uint8_t u8Checked; // k_u8Sensor... bits: fitted, and the station is not off
  uint8_t u8Failing; // those of them that do not respond
  bool bTestMode;
  long nUploadAgeS; // -1 = no upload since the last restart
};

constexpr size_t k_nApiTextMax = 2100; // fits every answer

// Each writes a complete JSON object.
void vApiReadings(const TApiData &stData, char *szOut, size_t nSize);
void vApiRain(const TApiData &stData, char *szOut, size_t nSize);
void vApiStatus(const TApiData &stData, char *szOut, size_t nSize);
void vApiAll(const TApiData &stData, char *szOut, size_t nSize);
// One number for a JSON list, null for NAN.
void vApiNumber(float fValue, int nDecimals, char *szOut, size_t nSize);

#endif // API_TEXT_H
