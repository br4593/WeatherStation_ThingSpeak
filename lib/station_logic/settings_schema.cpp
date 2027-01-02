#include "settings_schema.h"

#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TEXT_SETTING(key, section, label, type, member, minLength, note)                        \
  {key,       section, label, type, offsetof(TSettings, member),                                \
   minLength, sizeof(TSettings::member) - 1, nullptr, "", note}
#define NUMBER_SETTING(key, section, label, type, member, minValue, maxValue, unit, note)       \
  {key,     section, label, type, offsetof(TSettings, member), minValue, maxValue, nullptr, unit, \
   note}
#define CHOICE_SETTING(key, section, label, member, maxValue, choices, note)                    \
  {key, section,  label,   ESettingType::Choice, offsetof(TSettings, member),                   \
   0,   maxValue, choices, "",                   note}
#define FIELD_SETTING(key, label, member)                                                       \
  CHOICE_SETTING(key, k_szThingSpeak, label, member, 8,                                         \
                 "Do not upload|Field 1|Field 2|Field 3|Field 4|Field 5|Field 6|Field 7|Field 8", "")
#define FITTED_SETTING(key, label, member)                                                      \
  CHOICE_SETTING(key, k_szHardware, label, member, 1, "Fitted|Not fitted", "")

#define DEGREE "\xC2\xB0" // the degree sign in UTF-8

// The web page chooses an icon by these names.
static const char k_szAccess[] = "Login and setup network";
static const char k_szUnits[] = "Language and units";
static const char k_szThingSpeak[] = "ThingSpeak";
static const char k_szCalibration[] = "Calibration";
static const char k_szRain[] = "Rain totals";
static const char k_szTiming[] = "Timing";
static const char k_szHardware[] = "Lights and sensors";

const TSettingInfo k_astSettings[] = {
    TEXT_SETTING("web_user", k_szAccess, "Login name", ESettingType::Text, szWebUser, 1, ""),
    TEXT_SETTING("web_pass", k_szAccess, "New login password", ESettingType::Secret, szWebPassword,
                 8, "At least 8 characters"),
    TEXT_SETTING("ap_name", k_szAccess, "Setup network name", ESettingType::Text, szPortalName, 1,
                 "Shown when you hold the config button"),
    TEXT_SETTING("ap_pass", k_szAccess, "New setup network password", ESettingType::Secret,
                 szPortalPassword, 8, "Starts as the login password"),

    CHOICE_SETTING("u_lang", k_szUnits, "Default language", u32Language, 2,
                   "Same as the visitor's browser|English|Hebrew",
                   "For visitors who have not used the language button."),
    CHOICE_SETTING("u_temp", k_szUnits, "Temperature", u32UnitTemperature, 1,
                   DEGREE "C|" DEGREE "F", ""),
    CHOICE_SETTING("u_wind", k_szUnits, "Wind", u32UnitWind, 3, "km/h|m/s|mph|knots", ""),
    CHOICE_SETTING("u_press", k_szUnits, "Pressure", u32UnitPressure, 2, "hPa|mmHg|inHg", ""),
    CHOICE_SETTING("u_rain", k_szUnits, "Rain", u32UnitRain, 1, "mm|inches",
                   "Visitors can choose their own units. Uploads stay metric."),

    NUMBER_SETTING("ts_channel", k_szThingSpeak, "Channel number", ESettingType::Number, u32Channel,
                   0, 4294967295.0, "", "0 turns uploads off"),
    TEXT_SETTING("ts_key", k_szThingSpeak, "New write key", ESettingType::Secret, szWriteKey, 1,
                 ""),
    FIELD_SETTING("f_temp", "Temperature", u32FieldTemperature),
    FIELD_SETTING("f_hum", "Humidity", u32FieldHumidity),
    FIELD_SETTING("f_press", "Pressure", u32FieldPressure),
    FIELD_SETTING("f_wspd", "Wind speed", u32FieldWindSpeed),
    FIELD_SETTING("f_wdir", "Wind direction", u32FieldWindDirection),
    FIELD_SETTING("f_vpd", "Air dryness (VPD)", u32FieldVpd),
    FIELD_SETTING("f_heat", "Heat index", u32FieldHeatIndex),
    FIELD_SETTING("f_rain", "Rain", u32FieldRain),

    NUMBER_SETTING("w_vmin", k_szCalibration, "Wind speed: calm-air voltage",
                   ESettingType::Decimal, fWindVoltsMin, 0, 5, "V", ""),
    NUMBER_SETTING("w_vmax", k_szCalibration, "Wind speed: full-scale voltage",
                   ESettingType::Decimal, fWindVoltsMax, 0.5, 6, "V", ""),
    NUMBER_SETTING("w_max", k_szCalibration, "Wind speed: top speed", ESettingType::Decimal,
                   fWindSpeedMaxMps, 1, 100, "m/s", "At the full-scale voltage"),
    NUMBER_SETTING("d_vmax", k_szCalibration, "Wind direction: northwest voltage",
                   ESettingType::Decimal, fDirectionVoltsMax, 1, 6, "V", ""),
    NUMBER_SETTING("d_offset", k_szCalibration, "Wind direction correction", ESettingType::Decimal,
                   fDirectionOffsetDeg, -360, 360, DEGREE, ""),
    NUMBER_SETTING("t_offset", k_szCalibration, "Temperature correction", ESettingType::Decimal,
                   fTemperatureOffsetC, -20, 20, DEGREE "C", ""),
    NUMBER_SETTING("h_offset", k_szCalibration, "Humidity correction", ESettingType::Decimal,
                   fHumidityOffsetPct, -50, 50, "%", ""),
    NUMBER_SETTING("p_offset", k_szCalibration, "Pressure correction", ESettingType::Decimal,
                   fPressureOffsetHpa, -100, 100, "hPa", ""),
    NUMBER_SETTING("altitude", k_szCalibration, "Station altitude", ESettingType::Decimal,
                   fAltitudeM, -500, 9000, "m", "Used for the sea-level pressure"),
    NUMBER_SETTING("r_factor", k_szCalibration, "Rain multiplier", ESettingType::Decimal,
                   fRainFactor, 0.1, 10, "", ""),

    CHOICE_SETTING("r_upload", k_szRain, "Rain sent to ThingSpeak", u32RainUpload, 2,
                   "Running total for today|Since the last upload|Per period", ""),
    NUMBER_SETTING("r_period", k_szRain, "Period length", ESettingType::Number,
                   u32RainPeriodMinutes, 5, 1440, "min", "Counted from midnight"),
    CHOICE_SETTING("week_start", k_szRain, "Week starts on", u32FirstWeekday, 6,
                   "Sunday|Monday|Tuesday|Wednesday|Thursday|Friday|Saturday", ""),

    NUMBER_SETTING("climate_min", k_szTiming, "Measure temperature, humidity and pressure every",
                   ESettingType::Number, u32ClimateMinutes, 1, 1440, "min", ""),
    NUMBER_SETTING("wind_avg_s", k_szTiming, "Average and upload wind every", ESettingType::Number,
                   u32WindAverageS, 15, 3600, "s", ""),
    NUMBER_SETTING("upload_s", k_szTiming, "Shortest time between uploads", ESettingType::Number,
                   u32UploadMinS, 15, 3600, "s", ""),
    NUMBER_SETTING("restart_h", k_szTiming, "Routine restart every", ESettingType::Number,
                   u32RestartHours, 0, 720, "hours", "0 means never"),
    TEXT_SETTING("timezone", k_szTiming, "Time zone", ESettingType::Text, szTimezone, 3,
                 "In POSIX TZ format"),
    TEXT_SETTING("ntp", k_szTiming, "Time server", ESettingType::Text, szNtpServer, 1, ""),

    NUMBER_SETTING("led_red", k_szHardware, "Red light brightness", ESettingType::Number,
                   u32RedBrightness, 0, 255, "", "0 to 255"),
    NUMBER_SETTING("led_green", k_szHardware, "Green light brightness", ESettingType::Number,
                   u32GreenBrightness, 0, 255, "", "0 to 255"),
    NUMBER_SETTING("a_ads", k_szHardware, "Wind sensor converter (ADS1115)", ESettingType::Hex,
                   u32AddressAds1115, 0x48, 0x4B, "", ""),
    NUMBER_SETTING("a_sht", k_szHardware, "Temperature sensor (SHT31)", ESettingType::Hex,
                   u32AddressSht31, 0x44, 0x45, "", ""),
    NUMBER_SETTING("a_bme", k_szHardware, "Pressure sensor (BME280)", ESettingType::Hex,
                   u32AddressBme280, 0x76, 0x77, "", ""),
    FITTED_SETTING("x_wind", "Wind sensors", u32NoWind),
    FITTED_SETTING("x_climate", "Temperature and humidity sensor", u32NoClimate),
    FITTED_SETTING("x_press", "Air pressure sensor", u32NoPressure),
    FITTED_SETTING("x_rain", "Rain gauge", u32NoRain),
};
const size_t k_nSettingCount = sizeof(k_astSettings) / sizeof(k_astSettings[0]);

const TSettingInfo *pstFindSetting(const char *szKey) {
  for (size_t i = 0; i < k_nSettingCount; i++) {
    if (strcmp(k_astSettings[i].szKey, szKey) == 0) {
      return &k_astSettings[i];
    }
  }
  return nullptr;
}

const char *szPortalPasswordInUse(const TSettings &stSettings) {
  if (stSettings.szWebPassword[0] == '\0') {
    return "11223344";
  }
  return stSettings.szPortalPassword[0] != '\0' ? stSettings.szPortalPassword
                                                : stSettings.szWebPassword;
}

static bool bIsPrintable(const char *szText) {
  for (; *szText != '\0'; szText++) {
    const unsigned char u8Char = static_cast<unsigned char>(*szText);
    if (u8Char < 0x20 || u8Char == 0x7F) {
      return false;
    }
  }
  return true;
}

void vSettingToText(const TSettingInfo &stInfo, const TSettings &stSettings, char *szText,
                    size_t nSize) {
  const char *pMember = reinterpret_cast<const char *>(&stSettings) + stInfo.nOffset;
  switch (stInfo.eType) {
  case ESettingType::Text:
  case ESettingType::Secret:
    snprintf(szText, nSize, "%s", pMember);
    break;
  case ESettingType::Number:
  case ESettingType::Choice:
    snprintf(szText, nSize, "%lu",
             static_cast<unsigned long>(*reinterpret_cast<const uint32_t *>(pMember)));
    break;
  case ESettingType::Hex:
    snprintf(szText, nSize, "0x%lX",
             static_cast<unsigned long>(*reinterpret_cast<const uint32_t *>(pMember)));
    break;
  case ESettingType::Decimal:
    snprintf(szText, nSize, "%.7g", static_cast<double>(*reinterpret_cast<const float *>(pMember)));
    break;
  }
}

bool bParseDecimal(const char *szText, double dMin, double dMax, double &dValue) {
  char *pEnd = nullptr;
  const double dParsed = strtod(szText, &pEnd);
  if (pEnd == szText || *pEnd != '\0' || !(dParsed >= dMin && dParsed <= dMax)) {
    return false; // the comparison also rejects NAN
  }
  dValue = dParsed;
  return true;
}

bool bSettingFromText(const TSettingInfo &stInfo, const char *szText, TSettings &stSettings) {
  char *pMember = reinterpret_cast<char *>(&stSettings) + stInfo.nOffset;

  if (stInfo.eType == ESettingType::Text || stInfo.eType == ESettingType::Secret) {
    const size_t nLength = strlen(szText);
    if (nLength < stInfo.dMin || nLength > stInfo.dMax || !bIsPrintable(szText)) {
      return false;
    }
    memcpy(pMember, szText, nLength + 1);
    return true;
  }

  while (isspace(static_cast<unsigned char>(*szText))) {
    szText++;
  }
  char *pEnd = nullptr;
  errno = 0;
  if (stInfo.eType == ESettingType::Decimal) {
    double dValue = 0.0;
    if (!bParseDecimal(szText, stInfo.dMin, stInfo.dMax, dValue)) {
      return false;
    }
    *reinterpret_cast<float *>(pMember) = static_cast<float>(dValue);
    return true;
  }

  if (!isdigit(static_cast<unsigned char>(*szText))) {
    return false; // strtoul would accept a minus sign
  }
  const unsigned long ulValue = strtoul(szText, &pEnd, stInfo.eType == ESettingType::Hex ? 0 : 10);
  if (*pEnd != '\0' || errno == ERANGE || ulValue < stInfo.dMin || ulValue > stInfo.dMax) {
    return false;
  }
  *reinterpret_cast<uint32_t *>(pMember) = static_cast<uint32_t>(ulValue);
  return true;
}

void vSettingProblem(const TSettingInfo &stInfo, char *szText, size_t nSize) {
  switch (stInfo.eType) {
  case ESettingType::Text:
  case ESettingType::Secret:
    snprintf(szText, nSize, "Use %.0f to %.0f characters.", stInfo.dMin, stInfo.dMax);
    break;
  case ESettingType::Hex:
    snprintf(szText, nSize, "Choose an address from 0x%X to 0x%X.",
             static_cast<unsigned>(stInfo.dMin), static_cast<unsigned>(stInfo.dMax));
    break;
  case ESettingType::Decimal:
    snprintf(szText, nSize, "Enter a number from %g to %g.", stInfo.dMin, stInfo.dMax);
    break;
  case ESettingType::Number:
  case ESettingType::Choice:
    snprintf(szText, nSize, "Enter a whole number from %.0f to %.0f.", stInfo.dMin, stInfo.dMax);
    break;
  }
}

const char *szSettingsConflict(const TSettings &stSettings, const char **pszKey) {
  const char *szIgnored = nullptr;
  const char *&szKey = pszKey != nullptr ? *pszKey : szIgnored;
  if (stSettings.fWindVoltsMax - stSettings.fWindVoltsMin < 0.5f) {
    szKey = "w_vmax";
    return "The full-scale voltage must be at least 0.5 V above the calm-air voltage.";
  }
  if (strchr(stSettings.szWebUser, ':') != nullptr) {
    szKey = "web_user";
    return "The login name cannot contain a colon.";
  }
  const struct {
    const char *szKey;
    uint32_t u32Field;
  } astFields[] = {
      {"f_temp", stSettings.u32FieldTemperature}, {"f_hum", stSettings.u32FieldHumidity},
      {"f_press", stSettings.u32FieldPressure},   {"f_wspd", stSettings.u32FieldWindSpeed},
      {"f_wdir", stSettings.u32FieldWindDirection}, {"f_vpd", stSettings.u32FieldVpd},
      {"f_heat", stSettings.u32FieldHeatIndex},   {"f_rain", stSettings.u32FieldRain}};
  uint32_t u32Used = 0;
  for (const auto &stField : astFields) {
    if (stField.u32Field != 0 && (u32Used & (1u << stField.u32Field))) {
      szKey = stField.szKey;
      return "Another reading already uses this ThingSpeak field.";
    }
    u32Used |= 1u << stField.u32Field;
  }
  return nullptr;
}

const char *szWindRangeFromText(const char *szVoltsMin, const char *szVoltsMax,
                                const char *szSpeedMaxMps, TSettings &stSettings) {
  TSettings stNew = stSettings;
  if (!bSettingFromText(*pstFindSetting("w_vmin"), szVoltsMin, stNew)) {
    return "The calm-air voltage must be a number from 0 to 5.";
  }
  if (!bSettingFromText(*pstFindSetting("w_vmax"), szVoltsMax, stNew)) {
    return "The full-scale voltage must be a number from 0.5 to 6.";
  }
  if (!bSettingFromText(*pstFindSetting("w_max"), szSpeedMaxMps, stNew)) {
    return "The top wind speed must be a number from 1 to 100 m/s.";
  }
  if (const char *szConflict = szSettingsConflict(stNew)) {
    return szConflict;
  }
  stSettings = stNew;
  return nullptr;
}

bool bWifiDetailsValid(const char *szSsid, const char *szPassword) {
  const size_t nSsid = strlen(szSsid);
  const size_t nPassword = strlen(szPassword);
  return nSsid >= 1 && nSsid <= 32 && (nPassword == 0 || (nPassword >= 8 && nPassword <= 63)) &&
         bIsPrintable(szSsid) && bIsPrintable(szPassword);
}
