#include "network.h"

#include <ESPmDNS.h>
#include <Ticker.h>
#include <WiFi.h>
#include <WiFiManager.h>
#include <esp_wifi.h>
#include <station_logic.h>

#include "config.h"
#include "leds.h"
#include "rain.h"
#include "settings.h"
#include "station.h"
#include "web.h"

static WiFiManager s_oManager;
static WiFiManagerParameter *s_pUserField = nullptr;
static WiFiManagerParameter *s_pPasswordField = nullptr;
static uint32_t s_u32LastOnlineMs = 0;
static uint32_t s_u32LastReconnectMs = 0;
static bool s_bWasOnline = true;

static Ticker s_oButtonTicker;
static volatile EButtonEvent s_eButtonEvent = EButtonEvent::None;

// Polled by a timer, so presses also count while an upload keeps the loop busy.
static void vPollButton() {
  static CButtonDecoder s_oDecoder;
  const bool bDown = digitalRead(k_u8PinConfigButton) == LOW;
  const EButtonEvent eEvent = s_oDecoder.eUpdate(bDown, millis());
  if (eEvent != EButtonEvent::None) {
    s_eButtonEvent = eEvent;
  }
}

static EButtonEvent eTakeButtonEvent() {
  const EButtonEvent eEvent = s_eButtonEvent;
  s_eButtonEvent = EButtonEvent::None;
  return eEvent;
}

static void vResetSettings() {
  vSettingsReset();
  vRestartStation("settings reset with the config button");
}

// Returns true if the portal ended with a WiFi connection.
static bool bRunPortal() {
  const uint32_t u32StartMs = millis();
  while (s_oManager.getConfigPortalActive() && millis() - u32StartMs < k_u32PortalMaxMs) {
    vWatchdogFeed();
    vRainUpdate(); // the portal can stay open for a long time during a WiFi outage
    if (eTakeButtonEvent() == EButtonEvent::ResetSettings) {
      vResetSettings();
    }
    if (s_oManager.process()) {
      return true;
    }
    delay(5);
  }
  return false;
}

// Runs when the portal form is saved. Blank fields keep the current value.
static void vOnPortalSave() {
  TSettings stNew = g_stSettings;
  const char *szUser = s_pUserField->getValue();
  const char *szPassword = s_pPasswordField->getValue();
  bool bValid = true;
  if (szUser[0] != '\0') {
    bValid = bSettingFromText(*pstFindSetting("web_user"), szUser, stNew);
  }
  if (szPassword[0] != '\0') {
    bValid = bSettingFromText(*pstFindSetting("web_pass"), szPassword, stNew) && bValid;
  }
  if (bValid && szSettingsConflict(stNew) == nullptr && bSettingsSave(stNew)) {
    g_stSettings = stNew;
  } else {
    Serial.println("Web login not saved: it is invalid");
  }
  s_pPasswordField->setValue("", sizeof(stNew.szWebPassword) - 1); // never show it in the form
}

static void vSetUpPortal() {
  // The fields are used for as long as the station runs, so they are never deleted.
  const bool bFirst = !bSetupDone();
  s_pUserField = new WiFiManagerParameter(
      "web_user", bFirst ? "Choose a web user" : "New web user (blank = no change)",
      bFirst ? g_stSettings.szWebUser : "", sizeof(g_stSettings.szWebUser) - 1,
      bFirst ? "required" : "");
  s_pPasswordField = new WiFiManagerParameter(
      "web_pass",
      bFirst ? "Choose a web password (8+ characters)" : "New web password (blank = no change)", "",
      sizeof(g_stSettings.szWebPassword) - 1,
      bFirst ? "type='password' minlength='8' required" : "type='password' minlength='8'");
  s_oManager.addParameter(s_pUserField);
  s_oManager.addParameter(s_pPasswordField);
  s_oManager.setSaveParamsCallback(vOnPortalSave);

  static const char *s_aszMenu[] = {"wifi", "info", "exit"}; // no firmware upload without a login
  s_oManager.setMenu(s_aszMenu, 3);
  s_oManager.setTitle("Weather station setup");
  s_oManager.setDebugOutput(false); // its log would contain the passwords
  s_oManager.setConnectTimeout(k_u32ConnectTimeoutS);
  s_oManager.setConfigPortalTimeout(k_u32PortalTimeoutS);
  s_oManager.setConfigPortalBlocking(false); // lets bRunPortal() feed the watchdog
}

// Returns true if WiFi is connected.
static bool bStartPortal() {
  Serial.printf("Setup portal open: join the WiFi network %s\n", g_stSettings.szPortalName);
  s_oManager.startConfigPortal(g_stSettings.szPortalName, szPortalPasswordInUse(g_stSettings));
  return bRunPortal();
}

static bool bConnect() {
  if (!bSetupDone()) {
    return bStartPortal(); // also when WiFi details are known: the web login is missing
  }
  return s_oManager.autoConnect(g_stSettings.szPortalName, szPortalPasswordInUse(g_stSettings)) ||
         bRunPortal();
}

// Tries WiFi details from the /config page once, without touching the saved ones.
// They are written to flash only after they worked.
static void vTryNewWifi() {
  char szSsid[33];
  char szPassword[64];
  if (!bPendingWifiTake(szSsid, szPassword)) {
    return;
  }
  Serial.printf("Trying new WiFi network %s\n", szSsid);
  WiFi.mode(WIFI_STA);
  esp_wifi_set_storage(WIFI_STORAGE_RAM);
  WiFi.begin(szSsid, szPassword[0] != '\0' ? szPassword : nullptr);

  const uint32_t u32StartMs = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - u32StartMs < k_u32ConnectTimeoutS * 1000) {
    vWatchdogFeed();
    vRainUpdate();
    delay(100);
  }

  bool bSaved = false;
  if (WiFi.status() == WL_CONNECTED) {
    wifi_config_t stConfig;
    bSaved = esp_wifi_get_config(WIFI_IF_STA, &stConfig) == ESP_OK &&
             esp_wifi_set_storage(WIFI_STORAGE_FLASH) == ESP_OK &&
             esp_wifi_set_config(WIFI_IF_STA, &stConfig) == ESP_OK;
  }
  vWifiChangeSetFailed(!bSaved);
  if (!bSaved) {
    vRestartStation("new WiFi network failed, going back to the previous one");
  }
}

void vNetworkBegin() {
  pinMode(k_u8PinConfigButton, INPUT_PULLUP);
  s_oButtonTicker.attach_ms(k_u32ButtonPollMs, vPollButton);
  vSetGreenLed(ELedMode::Blink);

  vTryNewWifi();

  vSetUpPortal();
  vWatchdogFeed();
  if (!bConnect()) {
    vRestartStation("no WiFi connection", false);
  }
  if (!bSetupDone()) {
    vRestartStation("no web password was chosen");
  }

  WiFi.setAutoReconnect(true);
  s_u32LastOnlineMs = millis();
  vSetGreenLed(ELedMode::On);

  char szHost[33];
  vMakeHostName(g_stSettings.szPortalName, szHost, sizeof(szHost));
  if (MDNS.begin(szHost)) {
    MDNS.addService("http", "tcp", 80);
  }
  Serial.printf("WiFi connected: %s, open http://%s.local or http://%s\n", WiFi.SSID().c_str(),
                szHost, WiFi.localIP().toString().c_str());
}

static void vCheckConnection() {
  const bool bOnline = WiFi.status() == WL_CONNECTED;
  if (bOnline != s_bWasOnline) {
    s_bWasOnline = bOnline;
    s_u32LastReconnectMs = millis();
    vSetGreenLed(bOnline ? ELedMode::On : ELedMode::Blink);
    Serial.println(bOnline ? "WiFi is back" : "WiFi lost, reconnecting");
  }
  if (bOnline) {
    s_u32LastOnlineMs = millis();
    return;
  }
  if (millis() - s_u32LastOnlineMs >= g_stSettings.u32WifiGiveUpMinutes * k_u32MinuteMs) {
    vRestartStation("WiFi did not come back");
  }
  if (bIntervalElapsed(s_u32LastReconnectMs, k_u32WifiReconnectMs)) {
    WiFi.reconnect();
  }
}

static void vOpenPortal() {
  vSetGreenLed(ELedMode::Blink);
  vWebStop(); // the portal uses port 80 too
  bStartPortal();
  vRestartStation("WiFi setup portal closed");
}

static void vCheckButton() {
  switch (eTakeButtonEvent()) {
  case EButtonEvent::OpenPortal: vOpenPortal(); break;
  case EButtonEvent::ResetSettings: vResetSettings(); break;
  case EButtonEvent::None: break;
  }
}

void vNetworkUpdate() {
  vCheckConnection();
  vCheckButton();
}
