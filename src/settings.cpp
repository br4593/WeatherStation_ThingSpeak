#include "settings.h"

#include <Arduino.h>
#include <Preferences.h>

#include "secrets_check.h"

static constexpr char k_szStorageName[] = "settings";
static constexpr char k_szKeyNewSsid[] = "new_ssid";
static constexpr char k_szKeyNewPassword[] = "new_pass";
static constexpr char k_szKeyWifiFailed[] = "wifi_failed";

TSettings g_stSettings;

static TSettings stDefaults() {
  TSettings stSettings;
  strlcpy(stSettings.szWebUser, OTA_USER, sizeof(stSettings.szWebUser));
  strlcpy(stSettings.szWebPassword, OTA_PASS, sizeof(stSettings.szWebPassword));
  strlcpy(stSettings.szPortalName, WIFI_CONFIG_AP, sizeof(stSettings.szPortalName));
  strlcpy(stSettings.szPortalPassword, WIFI_CONFIG_PASS, sizeof(stSettings.szPortalPassword));
  strlcpy(stSettings.szWriteKey, WRITE_TS_API_KEY, sizeof(stSettings.szWriteKey));
  stSettings.u32Channel = TS_CH + 0; // a blank TS_CH gives 0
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
