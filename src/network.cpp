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

// Defined only by the restricted WiFiManager build in tools/provisioning_only.py.
extern void vRequireProvisioningOnlyWiFiManager();

static WiFiManager s_oManager;
static WiFiManagerParameter *s_pUserField = nullptr;
static WiFiManagerParameter *s_pPasswordField = nullptr;
static uint32_t s_u32PortalStartMs = 0;
static uint32_t s_u32LastReconnectMs = 0;
static bool s_bOnline = false;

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
  s_oManager.resetSettings(); // also forget the router in the WiFi driver's NVS
  vSettingsReset();
  vRestartStation("settings reset with the config button");
}

// Only first provisioning collects the web login. Commit it after WiFi connects.
static void vSaveFirstLogin() {
  TSettings stNew = g_stSettings;
  if (bSettingFromText(*pstFindSetting("web_user"), s_pUserField->getValue(), stNew) &&
      bSettingFromText(*pstFindSetting("web_pass"), s_pPasswordField->getValue(), stNew) &&
      szSettingsConflict(stNew) == nullptr && bSettingsSave(stNew)) {
    g_stSettings = stNew;
  } else {
    Serial.println("Web login not saved. Reopen setup with the config button.");
  }
}

static void vSetUpPortal() {
  vRequireProvisioningOnlyWiFiManager();
  if (!bSetupDone()) {
    s_pUserField = new WiFiManagerParameter(
        "web_user", "Choose a web user", g_stSettings.szWebUser,
        sizeof(g_stSettings.szWebUser) - 1, "required");
    s_pPasswordField = new WiFiManagerParameter(
        "web_pass", "Choose a web password (8+ characters)", "",
        sizeof(g_stSettings.szWebPassword) - 1, "type='password' minlength='8' required");
    s_oManager.addParameter(s_pUserField);
    s_oManager.addParameter(s_pPasswordField);
    s_oManager.setSaveConfigCallback(vSaveFirstLogin);
  }
  static const char *s_aszMenu[] = {"wifi", "exit"};
  s_oManager.setMenu(s_aszMenu, 2);
  s_oManager.setTitle("Weather station setup");
  s_oManager.setDebugOutput(false);
  s_oManager.setConnectTimeout(k_u32ConnectTimeoutS);
  s_oManager.setSaveConnectTimeout(k_u32ConnectTimeoutS);
  s_oManager.setConfigPortalTimeout(k_u32PortalTimeoutS);
  s_oManager.setWebPortalClientCheck(true);
  s_oManager.setConfigPortalBlocking(false);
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

static void vStartStationWifi() {
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(false); // retry on our own timer
  if (!WiFi.isConnected()) {
    WiFi.begin(); // saved router only, no automatic access point
  }
  s_u32LastReconnectMs = millis();
}

static void vOpenPortal() {
  if (s_bOnline) {
    vWebStop();
    MDNS.end();
    s_bOnline = false;
  }
  vSetGreenLed(ELedMode::Blink);
  WiFi.setAutoReconnect(false);
  WiFi.disconnect();
  s_u32PortalStartMs = millis();
  s_oManager.startConfigPortal(g_stSettings.szPortalName, szPortalPasswordInUse(g_stSettings));
  if (s_oManager.getConfigPortalActive() && !uint32_t(WiFi.softAPIP())) {
    s_oManager.stopConfigPortal();
  }
  if (s_oManager.getConfigPortalActive()) {
    Serial.printf("Setup portal open: join %s\n", g_stSettings.szPortalName);
  } else if (bSetupDone()) {
    vStartStationWifi();
  }
}

static void vProcessPortal() {
  if (millis() - s_u32PortalStartMs >= k_u32PortalMaxMs) {
    s_oManager.stopConfigPortal();
  } else {
    s_oManager.process();
  }
  // process() handles the form and connection attempt synchronously. Do not
  // let a later visitor see the previous attempt's credentials in the form.
  if (s_pPasswordField && s_pPasswordField->getValue()[0] != '\0') {
    s_pPasswordField->setValue("", sizeof(g_stSettings.szWebPassword) - 1);
    s_pUserField->setValue(g_stSettings.szWebUser, sizeof(g_stSettings.szWebUser) - 1);
  }
  if (s_oManager.getConfigPortalActive()) {
    return;
  }
  if (s_pPasswordField && bSetupDone()) {
    vRestartStation("first setup complete"); // discard first-login form and callback
    return;
  }
  if (bSetupDone()) {
    vStartStationWifi();
  } else {
    WiFi.mode(WIFI_OFF);
    Serial.println("Setup closed. Hold the config button for 3 seconds to try again.");
  }
}

void vNetworkBegin() {
  // Set DHCP's hostname before any path starts the station interface.
  WiFi.setHostname(k_szStationHostName);
  Serial.printf("Station hostname: %s\n", k_szStationHostName);

  pinMode(k_u8PinConfigButton, INPUT_PULLUP);
  s_oButtonTicker.attach_ms(k_u32ButtonPollMs, vPollButton);
  vSetGreenLed(ELedMode::Blink);
  vSetUpPortal();
  if (bSetupDone()) {
    vTryNewWifi();
    vStartStationWifi();
  } else {
    vOpenPortal();
  }
}

bool bNetworkOnline() { return s_bOnline; }

void vNetworkUpdate() {
  const EButtonEvent eEvent = eTakeButtonEvent();
  if (eEvent == EButtonEvent::ResetSettings) {
    vResetSettings();
    return;
  }
  if (s_oManager.getConfigPortalActive()) {
    vProcessPortal();
    return;
  }
  if (eEvent == EButtonEvent::OpenPortal) {
    vOpenPortal();
    return;
  }
  if (!bSetupDone()) {
    return;
  }

  const bool bOnline = WiFi.isConnected();
  if (bOnline != s_bOnline) {
    s_bOnline = bOnline;
    s_u32LastReconnectMs = millis();
    vSetGreenLed(bOnline ? ELedMode::On : ELedMode::Blink);
    if (bOnline) {
      const char *szHost = WiFi.getHostname();
      if (MDNS.begin(szHost)) {
        MDNS.addService("http", "tcp", 80);
      }
      vWebBegin();
      Serial.printf("WiFi connected: %s, open http://%s.local or http://%s\n",
                    WiFi.SSID().c_str(), szHost, WiFi.localIP().toString().c_str());
    } else {
      vWebStop();
      MDNS.end();
      Serial.println("WiFi lost, continuing offline");
    }
  }
  if (!bOnline && bIntervalElapsed(s_u32LastReconnectMs, k_u32WifiReconnectMs)) {
    if (!WiFi.reconnect()) {
      vStartStationWifi();
    }
  }
}
