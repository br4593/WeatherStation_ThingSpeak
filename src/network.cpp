#include "network.h"

#include <WiFi.h>
#include <WiFiManager.h>
#include <esp_wifi.h>

#include "config.h"
#include "leds.h"
#include "settings.h"
#include "station.h"
#include "web.h"

static WiFiManager s_oManager;
static uint32_t s_u32LastOnlineMs = 0;
static uint32_t s_u32LastReconnectMs = 0;
static uint32_t s_u32ButtonDownMs = 0;
static bool s_bWasOnline = true;
static bool s_bButtonArmed = false; // set once the button was seen released
static bool s_bButtonDown = false;

// Returns true if the portal ended with a WiFi connection.
static bool bRunPortal() {
  const uint32_t u32StartMs = millis();
  while (s_oManager.getConfigPortalActive() && millis() - u32StartMs < k_u32PortalMaxMs) {
    vWatchdogFeed();
    if (s_oManager.process()) {
      return true;
    }
    delay(5);
  }
  return false;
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
  vSetGreenLed(ELedMode::Blink);

  vTryNewWifi();

  s_oManager.setConnectTimeout(k_u32ConnectTimeoutS);
  s_oManager.setConfigPortalTimeout(k_u32PortalTimeoutS);
  s_oManager.setConfigPortalBlocking(false); // lets bRunPortal() feed the watchdog

  vWatchdogFeed();
  if (!s_oManager.autoConnect(g_stSettings.szPortalName, g_stSettings.szPortalPassword) && !bRunPortal()) {
    vRestartStation("no WiFi connection");
  }

  WiFi.setAutoReconnect(true);
  s_u32LastOnlineMs = millis();
  vSetGreenLed(ELedMode::On);
  Serial.printf("WiFi connected: %s, IP %s\n", WiFi.SSID().c_str(),
                WiFi.localIP().toString().c_str());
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
  Serial.println("Opening the WiFi setup portal");
  vSetGreenLed(ELedMode::Blink);
  vWebStop(); // the portal uses port 80 too
  s_oManager.startConfigPortal(g_stSettings.szPortalName, g_stSettings.szPortalPassword);
  bRunPortal();
  vRestartStation("WiFi setup portal closed");
}

// Released after 3 s: setup portal. Held for 10 s: reset the settings.
static void vCheckButton() {
  const uint32_t u32HeldMs = s_bButtonDown ? millis() - s_u32ButtonDownMs : 0;
  if (digitalRead(k_u8PinConfigButton) == HIGH) {
    s_bButtonArmed = true;
    s_bButtonDown = false;
    if (u32HeldMs >= k_u32ButtonPortalMs) {
      vOpenPortal();
    }
    return;
  }
  if (!s_bButtonArmed) {
    return; // held since boot, or stuck
  }
  if (!s_bButtonDown) {
    s_bButtonDown = true;
    s_u32ButtonDownMs = millis();
    return;
  }
  if (u32HeldMs >= k_u32ButtonResetMs) {
    vSettingsReset();
    vRestartStation("settings reset with the config button");
  }
}

void vNetworkUpdate() {
  vCheckConnection();
  vCheckButton();
}
