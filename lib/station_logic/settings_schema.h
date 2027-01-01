#ifndef SETTINGS_SCHEMA_H
#define SETTINGS_SCHEMA_H

// Everything that can be changed on the /config page. The table in the .cpp file
// drives the web form, validation and storage: add a setting there and here.

#include <stddef.h>
#include <stdint.h>

struct TSettings {
  // Login and setup access point. The firmware fills these from secrets.h.
  char szWebUser[33] = "";
  char szWebPassword[65] = "";
  char szPortalName[33] = "";
  char szPortalPassword[64] = "";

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

  // Timing
  uint32_t u32ClimateMinutes = 15;
  uint32_t u32WindAverageS = 60;
  uint32_t u32UploadMinS = 25;
  uint32_t u32WifiGiveUpMinutes = 5;
  uint32_t u32RestartHours = 24;
  char szTimezone[65] = "IST-2IDT,M3.4.4/26,M10.5.0"; // Jerusalem
  char szNtpServer[65] = "pool.ntp.org";

  // Hardware
  uint32_t u32RedBrightness = 255;
  uint32_t u32GreenBrightness = 255;
  uint32_t u32AddressAds1115 = 0x48;
  uint32_t u32AddressSht31 = 0x44;
  uint32_t u32AddressBme280 = 0x76;
};

enum class ESettingType : uint8_t { Text, Secret, Number, Hex, Decimal };

struct TSettingInfo {
  const char *szKey; // storage and form name, 15 characters at most
  const char *szSection;
  const char *szLabel;
  ESettingType eType;
  size_t nOffset;
  double dMin; // text and secrets: shortest and longest length
  double dMax;
};

constexpr size_t k_nSettingTextMax = 65; // buffer size that fits every setting as text

extern const TSettingInfo k_astSettings[];
extern const size_t k_nSettingCount;

void vSettingToText(const TSettingInfo &stInfo, const TSettings &stSettings, char *szText,
                    size_t nSize);
// Checks the text and stores it. Returns false and changes nothing if it is invalid.
bool bSettingFromText(const TSettingInfo &stInfo, const char *szText, TSettings &stSettings);
// Checks rules that involve several settings. Returns nullptr when all is well.
const char *szSettingsConflict(const TSettings &stSettings);
// New WiFi details: a blank password means an open network.
bool bWifiDetailsValid(const char *szSsid, const char *szPassword);

#endif // SETTINGS_SCHEMA_H
