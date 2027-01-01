#include "settings_schema.h"

#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TEXT_SETTING(key, section, label, type, member, minLength) \
  {key,       section,                                             \
   label,     type,                                                \
   offsetof(TSettings, member),                                    \
   minLength, sizeof(TSettings::member) - 1, nullptr}
#define NUMBER_SETTING(key, section, label, type, member, minValue, maxValue) \
  {key, section, label, type, offsetof(TSettings, member), minValue, maxValue, nullptr}
#define CHOICE_SETTING(key, section, label, member, maxValue, choices) \
  {key, section,  label,  ESettingType::Choice, offsetof(TSettings, member), \
   0,   maxValue, choices}

static const char k_szAccess[] = "Login and setup access point";
static const char k_szThingSpeak[] = "ThingSpeak (field 0 = do not upload)";
static const char k_szCalibration[] = "Calibration";
static const char k_szRain[] = "Rain totals";
static const char k_szTiming[] = "Timing";
static const char k_szHardware[] = "LEDs and I2C addresses";

const TSettingInfo k_astSettings[] = {
    TEXT_SETTING("web_user", k_szAccess, "Web user", ESettingType::Text, szWebUser, 1),
    TEXT_SETTING("web_pass", k_szAccess, "Web password (8+ characters)", ESettingType::Secret,
                 szWebPassword, 8),
    TEXT_SETTING("ap_name", k_szAccess, "Setup access point name", ESettingType::Text,
                 szPortalName, 1),
    TEXT_SETTING("ap_pass", k_szAccess,
                 "Setup access point password (8+ characters, starts as the web password)",
                 ESettingType::Secret, szPortalPassword, 8),

    NUMBER_SETTING("ts_channel", k_szThingSpeak, "Channel number", ESettingType::Number, u32Channel,
                   0, 4294967295.0),
    TEXT_SETTING("ts_key", k_szThingSpeak, "Write API key", ESettingType::Secret, szWriteKey, 1),
    NUMBER_SETTING("f_temp", k_szThingSpeak, "Temperature field", ESettingType::Number,
                   u32FieldTemperature, 0, 8),
    NUMBER_SETTING("f_hum", k_szThingSpeak, "Humidity field", ESettingType::Number,
                   u32FieldHumidity, 0, 8),
    NUMBER_SETTING("f_press", k_szThingSpeak, "Pressure field", ESettingType::Number,
                   u32FieldPressure, 0, 8),
    NUMBER_SETTING("f_wspd", k_szThingSpeak, "Wind speed field", ESettingType::Number,
                   u32FieldWindSpeed, 0, 8),
    NUMBER_SETTING("f_wdir", k_szThingSpeak, "Wind direction field", ESettingType::Number,
                   u32FieldWindDirection, 0, 8),
    NUMBER_SETTING("f_vpd", k_szThingSpeak, "VPD field", ESettingType::Number, u32FieldVpd, 0, 8),
    NUMBER_SETTING("f_heat", k_szThingSpeak, "Heat index field", ESettingType::Number,
                   u32FieldHeatIndex, 0, 8),
    NUMBER_SETTING("f_rain", k_szThingSpeak, "Rain field", ESettingType::Number, u32FieldRain, 0,
                   8),

    NUMBER_SETTING("w_vmin", k_szCalibration, "Wind speed sensor: volts in calm air",
                   ESettingType::Decimal, fWindVoltsMin, 0, 5),
    NUMBER_SETTING("w_vmax", k_szCalibration, "Wind speed sensor: volts at full scale",
                   ESettingType::Decimal, fWindVoltsMax, 0.5, 6),
    NUMBER_SETTING("w_max", k_szCalibration, "Wind speed sensor: full scale (m/s)",
                   ESettingType::Decimal, fWindSpeedMaxMps, 1, 100),
    NUMBER_SETTING("d_vmax", k_szCalibration, "Wind direction sensor: volts at northwest",
                   ESettingType::Decimal, fDirectionVoltsMax, 1, 6),
    NUMBER_SETTING("d_offset", k_szCalibration, "Wind direction correction (degrees)",
                   ESettingType::Decimal, fDirectionOffsetDeg, -360, 360),
    NUMBER_SETTING("t_offset", k_szCalibration, "Temperature correction (C)", ESettingType::Decimal,
                   fTemperatureOffsetC, -20, 20),
    NUMBER_SETTING("h_offset", k_szCalibration, "Humidity correction (%)", ESettingType::Decimal,
                   fHumidityOffsetPct, -50, 50),
    NUMBER_SETTING("p_offset", k_szCalibration, "Pressure correction (hPa)", ESettingType::Decimal,
                   fPressureOffsetHpa, -100, 100),
    NUMBER_SETTING("altitude", k_szCalibration, "Station altitude (m)", ESettingType::Decimal,
                   fAltitudeM, -500, 9000),
    NUMBER_SETTING("r_factor", k_szCalibration, "Rain multiplier", ESettingType::Decimal,
                   fRainFactor, 0.1, 10),

    CHOICE_SETTING("r_upload", k_szRain, "Rain field on ThingSpeak contains", u32RainUpload, 2,
                   "Rain today (running total)|Rain since the last upload|Rain per period"),
    NUMBER_SETTING("r_period", k_szRain, "Period length (minutes, counted from midnight)",
                   ESettingType::Number, u32RainPeriodMinutes, 5, 1440),
    CHOICE_SETTING("week_start", k_szRain, "First day of the week", u32FirstWeekday, 6,
                   "Sunday|Monday|Tuesday|Wednesday|Thursday|Friday|Saturday"),

    NUMBER_SETTING("climate_min", k_szTiming, "Temperature, humidity, pressure: every (minutes)",
                   ESettingType::Number, u32ClimateMinutes, 1, 1440),
    NUMBER_SETTING("wind_avg_s", k_szTiming, "Wind average and upload: every (seconds)",
                   ESettingType::Number, u32WindAverageS, 15, 3600),
    NUMBER_SETTING("upload_s", k_szTiming, "Shortest time between uploads (seconds)",
                   ESettingType::Number, u32UploadMinS, 15, 3600),
    NUMBER_SETTING("restart_h", k_szTiming, "Routine restart every (hours, 0 = never)",
                   ESettingType::Number, u32RestartHours, 0, 720),
    TEXT_SETTING("timezone", k_szTiming, "Timezone (POSIX TZ format)", ESettingType::Text,
                 szTimezone, 3),
    TEXT_SETTING("ntp", k_szTiming, "Time server", ESettingType::Text, szNtpServer, 1),

    NUMBER_SETTING("led_red", k_szHardware, "Red LED brightness (0-255)", ESettingType::Number,
                   u32RedBrightness, 0, 255),
    NUMBER_SETTING("led_green", k_szHardware, "Green LED brightness (0-255)", ESettingType::Number,
                   u32GreenBrightness, 0, 255),
    NUMBER_SETTING("a_ads", k_szHardware, "ADS1115 address (0x48-0x4B)", ESettingType::Hex,
                   u32AddressAds1115, 0x48, 0x4B),
    NUMBER_SETTING("a_sht", k_szHardware, "SHT31 address (0x44-0x45)", ESettingType::Hex,
                   u32AddressSht31, 0x44, 0x45),
    NUMBER_SETTING("a_bme", k_szHardware, "BME280 address (0x76-0x77)", ESettingType::Hex,
                   u32AddressBme280, 0x76, 0x77),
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

const char *szSettingsConflict(const TSettings &stSettings) {
  if (stSettings.fWindVoltsMax - stSettings.fWindVoltsMin < 0.5f) {
    return "Wind speed sensor: full scale volts must be at least 0.5 V above calm air volts.";
  }
  if (strchr(stSettings.szWebUser, ':') != nullptr) {
    return "The web user cannot contain a colon.";
  }
  const uint32_t au32Fields[] = {
      stSettings.u32FieldTemperature, stSettings.u32FieldHumidity,      stSettings.u32FieldPressure,
      stSettings.u32FieldWindSpeed,   stSettings.u32FieldWindDirection, stSettings.u32FieldVpd,
      stSettings.u32FieldHeatIndex,   stSettings.u32FieldRain};
  uint32_t u32Used = 0;
  for (uint32_t u32Field : au32Fields) {
    if (u32Field != 0 && (u32Used & (1u << u32Field))) {
      return "Two readings use the same ThingSpeak field.";
    }
    u32Used |= 1u << u32Field;
  }
  return nullptr;
}

const char *szWindRangeFromText(const char *szVoltsMin, const char *szVoltsMax,
                                const char *szSpeedMaxMps, TSettings &stSettings) {
  TSettings stNew = stSettings;
  if (!bSettingFromText(*pstFindSetting("w_vmin"), szVoltsMin, stNew)) {
    return "The calm air volts must be a number from 0 to 5.";
  }
  if (!bSettingFromText(*pstFindSetting("w_vmax"), szVoltsMax, stNew)) {
    return "The full scale volts must be a number from 0.5 to 6.";
  }
  if (!bSettingFromText(*pstFindSetting("w_max"), szSpeedMaxMps, stNew)) {
    return "The full scale speed must be a number from 1 to 100 m/s.";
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
