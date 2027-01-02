#include "web_config.h"

#include <WiFi.h>

#include "rain.h"
#include "settings.h"
#include "station.h"
#include "web_auth.h"
#include "web_json.h"

static constexpr uint32_t k_u32RestartDelayMs = 1500;
static constexpr double k_dRainTotalMaxMm = 20000.0;

static WebServer *s_pServer = nullptr;
static bool s_bRestart = false;
static uint32_t s_u32SavedMs = 0;

static String strSetting(const TSettingInfo &stInfo) {
  char szText[k_nSettingTextMax] = "";
  if (stInfo.eType != ESettingType::Secret) { // saved secrets are never sent to the browser
    vSettingToText(stInfo, g_stSettings, szText, sizeof(szText));
  }
  char szLimit[24];
  String strJson = "{";
  strJson.reserve(384);
  vAddText(strJson, "key", stInfo.szKey);
  vAddText(strJson, "section", stInfo.szSection);
  vAddText(strJson, "label", stInfo.szLabel);
  vAddInteger(strJson, "type", static_cast<long>(stInfo.eType));
  vAddText(strJson, "value", szText);
  snprintf(szLimit, sizeof(szLimit), "%.10g", stInfo.dMin);
  vAddJson(strJson, "min", szLimit);
  snprintf(szLimit, sizeof(szLimit), "%.10g", stInfo.dMax);
  vAddJson(strJson, "max", szLimit);
  vAddText(strJson, "choices", stInfo.szChoices != nullptr ? stInfo.szChoices : "");
  vAddText(strJson, "unit", stInfo.szUnit);
  vAddText(strJson, "note", stInfo.szNote);
  return strJson + "}";
}

// Sent in pieces, so the whole list never has to fit in memory.
static void vHandleSettings() {
  s_pServer->sendHeader("Cache-Control", "no-store");
  s_pServer->setContentLength(CONTENT_LENGTH_UNKNOWN);
  s_pServer->send(200, "application/json", "");
  String strJson = "{";
  vAddText(strJson, "token", szWebToken());
  vAddText(strJson, "ssid", WiFi.SSID().c_str());
  vAddBool(strJson, "wifiFailed", bWifiChangeFailed());
  s_pServer->sendContent(strJson + ",\"settings\":[");
  for (size_t i = 0; i < k_nSettingCount; i++) {
    s_pServer->sendContent((i > 0 ? "," : "") + strSetting(k_astSettings[i]));
  }
  s_pServer->sendContent("]}");
  s_pServer->sendContent("");
}

// strErrors is a JSON object with a message for each wrong field.
static void vReply(bool bOk, const char *szMessage, const String &strErrors = "{}") {
  String strJson = "{";
  vAddBool(strJson, "ok", bOk);
  vAddText(strJson, "message", szMessage);
  vAddJson(strJson, "errors", strErrors.c_str());
  strJson += "}";
  vWebSendJson(strJson);
}

// Blank means no change.
static void vReadRainTotal(const char *szName, String &strErrors, bool &bSet, double &dValue) {
  const String strValue = s_pServer->arg(szName);
  bSet = !strValue.isEmpty();
  if (bSet && !bParseDecimal(strValue.c_str(), 0, k_dRainTotalMaxMm, dValue)) {
    vAddText(strErrors, szName, "Enter a number from 0 to 20000.");
  }
}

// With check=1 the values are only checked. Nothing is stored unless all are valid.
static void vHandleSave() {
  if (!bWebTokenValid()) {
    vReply(false, "This page is out of date. Nothing was saved. Please reload it.");
    return;
  }
  TSettings stNew = g_stSettings;
  String strErrors = "{";
  for (size_t i = 0; i < k_nSettingCount; i++) {
    const TSettingInfo &stInfo = k_astSettings[i];
    if (!s_pServer->hasArg(stInfo.szKey)) {
      continue;
    }
    const String strValue = s_pServer->arg(stInfo.szKey);
    if (stInfo.eType == ESettingType::Secret && strValue.isEmpty()) {
      continue;
    }
    if (!bSettingFromText(stInfo, strValue.c_str(), stNew)) {
      char szProblem[64];
      vSettingProblem(stInfo, szProblem, sizeof(szProblem));
      vAddText(strErrors, stInfo.szKey, szProblem);
    }
  }
  const char *szConflictKey = "";
  if (strErrors.length() == 1) {
    if (const char *szConflict = szSettingsConflict(stNew, &szConflictKey)) {
      vAddText(strErrors, szConflictKey, szConflict);
    }
  }

  const String strSsid = s_pServer->arg("wifi_ssid");
  const String strPassword = s_pServer->arg("wifi_pass");
  const bool bNewWifi = !strSsid.isEmpty();
  if (!bNewWifi && !strPassword.isEmpty()) {
    vAddText(strErrors, "wifi_ssid", "Enter the network name as well as its password.");
  } else if (bNewWifi && !bWifiDetailsValid(strSsid.c_str(), strPassword.c_str())) {
    vAddText(strErrors, "wifi_pass",
             "Use 8 to 63 characters, or none for an open network. The name can have 32.");
  }

  bool bSetMonth = false;
  bool bSetYear = false;
  double dMonth = 0.0;
  double dYear = 0.0;
  vReadRainTotal("rain_month", strErrors, bSetMonth, dMonth);
  vReadRainTotal("rain_year", strErrors, bSetYear, dYear);

  if (strErrors.length() > 1) {
    vReply(false, "Nothing was saved. Please check the marked fields.", strErrors + "}");
    return;
  }
  if (s_pServer->arg("check") == "1") {
    vReply(true, "All values are valid.");
    return;
  }

  if (!bSettingsSave(stNew) ||
      (bNewWifi && !bPendingWifiSave(strSsid.c_str(), strPassword.c_str()))) {
    vReply(false, "The station could not store all of the settings. Please try again.");
    return;
  }
  if (bSetMonth) { // stored by the restart below
    vRainSetMonthTotal(static_cast<float>(dMonth), stNew.fRainFactor);
  }
  if (bSetYear) {
    vRainSetYearTotal(static_cast<float>(dYear), stNew.fRainFactor);
  }
  if (!bNewWifi) {
    vWifiChangeSetFailed(false); // the message about it has been seen
  }
  vReply(true, bNewWifi ? "Saved. The station is restarting and will try the new network. If that "
                          "fails, it goes back to the current one."
                        : "Saved. The station is restarting; this takes about 20 seconds.");
  s_bRestart = true;
  s_u32SavedMs = millis();
}

void vWebConfigBegin(WebServer &oServer) {
  s_pServer = &oServer;
  vWebOnAdminPage("/config");
  vWebOnAdminAction("/config", vHandleSave);
  vWebOnAdminData("/api/settings", vHandleSettings);
}

void vWebConfigUpdate() {
  if (s_bRestart && millis() - s_u32SavedMs >= k_u32RestartDelayMs) {
    vRestartStation(ERestart::SettingsChanged);
  }
}
