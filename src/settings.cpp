#include "settings.h"

#include <Arduino.h>
#include <Preferences.h>

static constexpr char k_szStorageName[] = "settings";
static constexpr char k_szKeyNewSsid[] = "new_ssid";
static constexpr char k_szKeyNewPassword[] = "new_pass";
static constexpr char k_szKeyWifiFailed[] = "wifi_failed";

TSettings g_stSettings;

static TSettings stDefaults() {
  TSettings stSettings;
  // The last two bytes of the MAC address tell several stations apart.
  const uint64_t u64Mac = ESP.getEfuseMac();
  snprintf(stSettings.szPortalName, sizeof(stSettings.szPortalName), "WeatherStation-%02X%02X",
           static_cast<unsigned>(u64Mac >> 32 & 0xFF), static_cast<unsigned>(u64Mac >> 40 & 0xFF));
  return stSettings;
}

void vSettingsBegin() {
  g_stSettings = stDefaults();

  Preferences oStorage;
  if (!oStorage.begin(k_szStorageName, true)) {
    return; // nothing saved yet
  }
  for (size_t i = 0; i < k_nSettingCount; i++) {
    const TSettingInfo &stInfo = k_astSettings[i];
    if (oStorage.isKey(stInfo.szKey) &&
        !bSettingFromText(stInfo, oStorage.getString(stInfo.szKey).c_str(), g_stSettings)) {
      Serial.printf("Ignoring invalid saved setting %s\n", stInfo.szKey);
    }
  }
  oStorage.end();
}

bool bSetupDone() { return g_stSettings.szWebPassword[0] != '\0'; }

bool bSettingsSave(const TSettings &stSettings) {
  const TSettings stDefault = stDefaults();
  Preferences oStorage;
  if (!oStorage.begin(k_szStorageName, false)) {
    return false;
  }
  bool bOk = true;
  for (size_t i = 0; i < k_nSettingCount; i++) {
    const TSettingInfo &stInfo = k_astSettings[i];
    char szNew[k_nSettingTextMax];
    char szDefault[k_nSettingTextMax];
    vSettingToText(stInfo, stSettings, szNew, sizeof(szNew));
    vSettingToText(stInfo, stDefault, szDefault, sizeof(szDefault));
    const bool bStored = oStorage.isKey(stInfo.szKey);
    if (strcmp(szNew, szDefault) == 0) {
      bOk &= !bStored || oStorage.remove(stInfo.szKey);
    } else if (!bStored || oStorage.getString(stInfo.szKey) != szNew) {
      bOk &= oStorage.putString(stInfo.szKey, szNew) == strlen(szNew);
    }
  }
  oStorage.end();
  return bOk;
}

void vSettingsReset() {
  Preferences oStorage;
  if (oStorage.begin(k_szStorageName, false)) {
    oStorage.clear();
    oStorage.end();
  }
}

bool bPendingWifiSave(const char *szSsid, const char *szPassword) {
  Preferences oStorage;
  if (!oStorage.begin(k_szStorageName, false)) {
    return false;
  }
  // The name goes last, because its presence marks the details as complete.
  bool bOk = oStorage.putString(k_szKeyNewPassword, szPassword) == strlen(szPassword);
  bOk = bOk && oStorage.putString(k_szKeyNewSsid, szSsid) == strlen(szSsid);
  oStorage.end();
  return bOk;
}

bool bPendingWifiTake(char (&szSsid)[33], char (&szPassword)[64]) {
  Preferences oStorage;
  if (!oStorage.begin(k_szStorageName, false)) {
    return false;
  }
  const bool bFound = oStorage.isKey(k_szKeyNewSsid);
  if (bFound) {
    strlcpy(szSsid, oStorage.getString(k_szKeyNewSsid).c_str(), sizeof(szSsid));
    strlcpy(szPassword, oStorage.getString(k_szKeyNewPassword).c_str(), sizeof(szPassword));
    oStorage.remove(k_szKeyNewSsid);
    oStorage.remove(k_szKeyNewPassword);
  }
  oStorage.end();
  return bFound;
}

void vWifiChangeSetFailed(bool bFailed) {
  Preferences oStorage;
  if (oStorage.begin(k_szStorageName, false)) {
    oStorage.putBool(k_szKeyWifiFailed, bFailed);
    oStorage.end();
  }
}

bool bWifiChangeFailed() {
  Preferences oStorage;
  bool bFailed = false;
  if (oStorage.begin(k_szStorageName, true)) {
    bFailed = oStorage.isKey(k_szKeyWifiFailed) && oStorage.getBool(k_szKeyWifiFailed);
    oStorage.end();
  }
  return bFailed;
}
