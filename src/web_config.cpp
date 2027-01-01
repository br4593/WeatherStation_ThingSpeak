#include "web_config.h"

#include <WiFi.h>

#include "rain.h"
#include "settings.h"
#include "station.h"
#include "web_auth.h"

static constexpr uint32_t k_u32RestartDelayMs = 1500;
static constexpr double k_dRainTotalMaxMm = 20000.0;

static WebServer *s_pServer = nullptr;
static bool s_bRestart = false;
static uint32_t s_u32SavedMs = 0;

static String strEscape(const char *szText) {
  String strResult;
  for (; *szText != '\0'; szText++) {
    switch (*szText) {
    case '&': strResult += "&amp;"; break;
    case '<': strResult += "&lt;"; break;
    case '>': strResult += "&gt;"; break;
    case '"': strResult += "&quot;"; break;
    case '\'': strResult += "&#39;"; break;
    default: strResult += *szText;
    }
  }
  return strResult;
}

static void vSendInput(const char *szName, const char *szLabel, const char *szAttributes,
                       const String &strValue) {
  String strHtml = "<label>";
  strHtml += szLabel;
  strHtml += "<input name=\"";
  strHtml += szName;
  strHtml += "\" value=\"";
  strHtml += strValue;
  strHtml += "\" ";
  strHtml += szAttributes;
  strHtml += "></label>";
  s_pServer->sendContent(strHtml);
}

static void vSendChoice(const TSettingInfo &stInfo, uint32_t u32Selected) {
  String strHtml = "<label>";
  strHtml += stInfo.szLabel;
  strHtml += "<select name=\"";
  strHtml += stInfo.szKey;
  strHtml += "\">";
  const char *szName = stInfo.szChoices;
  for (uint32_t i = 0; szName != nullptr; i++) {
    const char *szEnd = strchr(szName, '|');
    const size_t nLength = szEnd != nullptr ? szEnd - szName : strlen(szName);
    char szOption[120];
    snprintf(szOption, sizeof(szOption), "<option value=\"%lu\"%s>%.*s</option>",
             static_cast<unsigned long>(i), i == u32Selected ? " selected" : "",
             static_cast<int>(nLength), szName);
    strHtml += szOption;
    szName = szEnd != nullptr ? szEnd + 1 : nullptr;
  }
  strHtml += "</select></label>";
  s_pServer->sendContent(strHtml);
}

static void vSendSetting(const TSettingInfo &stInfo) {
  if (stInfo.eType == ESettingType::Secret) {
    // Saved secrets are never sent to the browser.
    vSendInput(stInfo.szKey, stInfo.szLabel,
               "type=\"password\" autocomplete=\"new-password\" placeholder=\"unchanged\"", "");
    return;
  }
  char szText[k_nSettingTextMax];
  vSettingToText(stInfo, g_stSettings, szText, sizeof(szText));
  if (stInfo.eType == ESettingType::Choice) {
    vSendChoice(stInfo, strtoul(szText, nullptr, 10));
    return;
  }
  vSendInput(stInfo.szKey, stInfo.szLabel, "", strEscape(szText));
}

// Sent in pieces, so the whole page never has to fit in memory.
static void vHandleForm() {
  if (!bWebAuthorized()) {
    return;
  }
  s_pServer->sendHeader("Cache-Control", "no-store");
  s_pServer->sendHeader("X-Frame-Options", "DENY");
  s_pServer->setContentLength(CONTENT_LENGTH_UNKNOWN);
  s_pServer->send(200, "text/html", "");
  s_pServer->sendContent(
      "<!DOCTYPE html><html><head><meta charset=\"utf-8\"><title>Station settings</title>"
      "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\"><style>"
      "body{font-family:sans-serif;max-width:40em;margin:1em auto;padding:0 1em}"
      "label{display:block;margin:.7em 0}input,select{display:block;width:100%;"
      "box-sizing:border-box;padding:.4em;font-size:1em}"
      "button{padding:.7em 2em;font-size:1em;margin:1em 0}</style>"
      "</head><body><h1>Station settings</h1><p><a href=\"/sensors\">Sensors</a> | "
      "<a href=\"/debug\">Sensor test</a> | <a href=\"/update\">Firmware update</a></p>"
      "<p>Passwords and keys are not shown. Leave them blank to keep the current ones. "
      "The station restarts after saving.</p>");
  if (bWifiChangeFailed()) {
    s_pServer->sendContent("<p><b>The last WiFi change did not connect, so the previous network "
                           "was kept.</b></p>");
  }
  s_pServer->sendContent(String("<form method=\"post\" action=\"/config\"><input type=\"hidden\" "
                         "name=\"token\" value=\"") +
                         szWebToken() + "\"><h2>WiFi</h2><p>Connected to " +
                         strEscape(WiFi.SSID().c_str()) + "</p>");
  vSendInput("wifi_ssid", "New network name (blank = no change)", "", "");
  vSendInput("wifi_pass", "New network password (blank = open network)",
             "type=\"password\" autocomplete=\"new-password\"", "");

  const char *szSection = "";
  for (size_t i = 0; i < k_nSettingCount; i++) {
    if (strcmp(szSection, k_astSettings[i].szSection) != 0) {
      szSection = k_astSettings[i].szSection;
      s_pServer->sendContent(String("<h2>") + szSection + "</h2>");
    }
    vSendSetting(k_astSettings[i]);
  }
  s_pServer->sendContent("<h2>Correct the rain totals</h2><p>For example, to include rain "
                         "measured before this station was installed.</p>");
  vSendInput("rain_month", "Set rain this month to (mm, blank = no change)", "", "");
  vSendInput("rain_year", "Set rain this year to (mm, blank = no change)", "", "");
  s_pServer->sendContent("<button>Save and restart</button></form></body></html>");
  s_pServer->sendContent("");
}

static void vReply(int nStatus, const String &strMessage) {
  s_pServer->send(nStatus, "text/html",
                  "<!DOCTYPE html><html><body><p>" + strMessage +
                      "</p><p><a href=\"/config\">Back to settings</a></p></body></html>");
}

static void vHandleSave() {
  if (!bWebAuthorized()) {
    return;
  }
  if (!bWebTokenValid()) {
    vReply(403, "This form is out of date. Nothing was saved. Open the settings page again.");
    return;
  }

  TSettings stNew = g_stSettings;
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
      vReply(400, String("Nothing was saved. Invalid value for: ") + stInfo.szLabel);
      return;
    }
  }
  if (const char *szConflict = szSettingsConflict(stNew)) {
    vReply(400, String("Nothing was saved. ") + szConflict);
    return;
  }

  const String strSsid = s_pServer->arg("wifi_ssid");
  const String strPassword = s_pServer->arg("wifi_pass");
  const bool bNewWifi = !strSsid.isEmpty();
  if (!bNewWifi && !strPassword.isEmpty()) {
    vReply(400, "Nothing was saved. Enter the network name as well as its password.");
    return;
  }
  if (bNewWifi && !bWifiDetailsValid(strSsid.c_str(), strPassword.c_str())) {
    vReply(400, "Nothing was saved. The WiFi name or password has an invalid length.");
    return;
  }

  const String strMonth = s_pServer->arg("rain_month");
  const String strYear = s_pServer->arg("rain_year");
  double dMonth = 0.0;
  double dYear = 0.0;
  if ((!strMonth.isEmpty() && !bParseDecimal(strMonth.c_str(), 0, k_dRainTotalMaxMm, dMonth)) ||
      (!strYear.isEmpty() && !bParseDecimal(strYear.c_str(), 0, k_dRainTotalMaxMm, dYear))) {
    vReply(400, "Nothing was saved. The rain totals must be numbers from 0 to 20000.");
    return;
  }

  if (!bSettingsSave(stNew) ||
      (bNewWifi && !bPendingWifiSave(strSsid.c_str(), strPassword.c_str()))) {
    vReply(500, "The station could not store all of the settings. Please try again.");
    return;
  }
  if (!strMonth.isEmpty()) { // stored by the restart below
    vRainSetMonthTotal(static_cast<float>(dMonth), stNew.fRainFactor);
  }
  if (!strYear.isEmpty()) {
    vRainSetYearTotal(static_cast<float>(dYear), stNew.fRainFactor);
  }
  if (!bNewWifi) {
    vWifiChangeSetFailed(false); // the message about it has been seen
  }
  vReply(200, bNewWifi ? "Saved. The station is restarting and will try the new network. If that "
                         "fails, it goes back to the current one."
                       : "Saved. The station is restarting; wait about 20 seconds.");
  s_bRestart = true;
  s_u32SavedMs = millis();
}

void vWebConfigBegin(WebServer &oServer) {
  s_pServer = &oServer;
  oServer.on("/config", HTTP_GET, vHandleForm);
  oServer.on("/config", HTTP_POST, vHandleSave);
}

void vWebConfigUpdate() {
  if (s_bRestart && millis() - s_u32SavedMs >= k_u32RestartDelayMs) {
    vRestartStation("settings changed");
  }
}
