#ifndef SETTINGS_SCHEMA_H
#define SETTINGS_SCHEMA_H

// Everything that can be changed on the /config page. The table in the .cpp file
// drives the web form, validation and storage: add a setting there and here.

#include <stddef.h>
#include <stdint.h>

enum class ELanguage : uint32_t { Browser, English, Hebrew };

struct TSettings {
  // Login and setup access point. No web password = first setup is not done yet.
  char szWebUser[33] = "admin";
  char szWebPassword[64] = "";
  char szPortalName[33] = "WeatherStation"; // the firmware adds a part of the chip ID
  char szPortalPassword[64] = ""; // blank = same as the web password

  // ThingSpeak. Field 0 = do not upload.
  uint32_t u32Channel = 0;
  char szWriteKey[33] = "";
  uint32_t u32FieldTemperature = 1;
  uint32_t u32FieldHumidity = 2;
  uint32_t u32FieldPressure = 3;
  uint32_t u32FieldWindSpeed = 4;
  uint32_t u32FieldWindDirection = 5;
  uint32_t u32FieldVpd = 6;
  uint32_t u32FieldHeatIndex = 7;
  uint32_t u32FieldRain = 8;

  // Calibration
  float fWindVoltsMin = 0.0f;
  float fWindVoltsMax = 5.0f;
  float fWindSpeedMaxMps = 30.0f;
  float fDirectionVoltsMax = 5.0f;
  float fDirectionOffsetDeg = 0.0f;
  float fTemperatureOffsetC = 0.0f;
  float fHumidityOffsetPct = 0.0f;
  float fPressureOffsetHpa = 0.0f;
  float fAltitudeM = 63.0f;
  float fRainFactor = 1.0f;

  uint32_t u32Language = 0; // ELanguage: of the web pages, until the visitor chooses one

  // Units on the web pages. Uploads and stored values are always metric.
  uint32_t u32UnitTemperature = 0;
  uint32_t u32UnitWind = 0;
  uint32_t u32UnitPressure = 0;
  uint32_t u32UnitRain = 0;

  // Rain totals
  uint32_t u32RainUpload = 2; // ERainUpload: per period
  uint32_t u32RainPeriodMinutes = 60;
  uint32_t u32FirstWeekday = 0; // 0 = Sunday

  // Timing
  uint32_t u32ClimateMinutes = 15;
  uint32_t u32WindAverageS = 60;
  uint32_t u32UploadMinS = 25;
  uint32_t u32RestartHours = 24;
  char szTimezone[65] = "IST-2IDT,M3.4.4/26,M10.5.0"; // Jerusalem
  char szNtpServer[65] = "pool.ntp.org";

  // Hardware
  uint32_t u32RedBrightness = 255;
  uint32_t u32GreenBrightness = 255;
  uint32_t u32AddressAds1115 = 0x48;
  uint32_t u32AddressSht31 = 0x44;
  uint32_t u32AddressBme280 = 0x76;
  // 1 = the station does not have this sensor, so it is not checked and causes no error
  uint32_t u32NoWind = 0;
  uint32_t u32NoClimate = 0;
  uint32_t u32NoPressure = 0;
  uint32_t u32NoRain = 0;
};

enum class ESettingType : uint8_t { Text, Secret, Number, Hex, Decimal, Choice };

struct TSettingInfo {
  const char *szKey; // storage and form name, 15 characters at most
  const char *szSection;
  const char *szLabel;
  ESettingType eType;
  size_t nOffset;
  double dMin; // text and secrets: shortest and longest length
  double dMax;
  const char *szChoices; // for Choice: the names of 0, 1, 2..., separated by |
  const char *szUnit;
  const char *szNote; // a short explanation, or ""
};

constexpr size_t k_nSettingTextMax = 65; // buffer size that fits every setting as text

extern const TSettingInfo k_astSettings[];
extern const size_t k_nSettingCount;

void vSettingToText(const TSettingInfo &stInfo, const TSettings &stSettings, char *szText,
                    size_t nSize);
const TSettingInfo *pstFindSetting(const char *szKey); // nullptr if unknown
// Checks the text and stores it. Returns false and changes nothing if it is invalid.
bool bSettingFromText(const TSettingInfo &stInfo, const char *szText, TSettings &stSettings);
// Strict number check, also used for form fields that are not settings.
bool bParseDecimal(const char *szText, double dMin, double dMax, double &dValue);
// Checks rules that involve several settings. Returns nullptr when all is well.
// pszKey receives the setting to correct.
const char *szSettingsConflict(const TSettings &stSettings, const char **pszKey = nullptr);
// What to enter instead, after bSettingFromText() refused a value.
void vSettingProblem(const TSettingInfo &stInfo, char *szText, size_t nSize);
// Changes the wind speed sensor's range as a whole. Returns nullptr when it is stored, or
// the problem, and then changes nothing.
const char *szWindRangeFromText(const char *szVoltsMin, const char *szVoltsMax,
                                const char *szSpeedMaxMps, TSettings &stSettings);
// Setup uses the initial password until the owner chooses a web login.
const char *szPortalPasswordInUse(const TSettings &stSettings);
constexpr char k_szStationHostName[] = "WeatherStation";
// New WiFi details: a blank password means an open network.
bool bWifiDetailsValid(const char *szSsid, const char *szPassword);

#endif // SETTINGS_SCHEMA_H
