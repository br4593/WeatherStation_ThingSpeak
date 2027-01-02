#include "web.h"

#include <ElegantOTA.h>
#include <WebServer.h>

#include "config.h"
#include "history_log.h"
#include "network.h"
#include "rain.h"
#include "station.h"
#include "station_health.h"
#include "web_api.h"
#include "web_auth.h"
#include "web_config.h"
#include "web_debug.h"
#include "web_status.h"

static constexpr uint32_t k_u32UpdateIdleMs = 2 * k_u32MinuteMs;

static CStationServer s_oServer(80);
static uint32_t s_u32UpdateMs = 0; // last sign of life of a firmware update

static void vOnOtaStart() {
  Serial.println("OTA update started");
  if (Update.isRunning()) {
    Update.abort(); // left over from an upload that was interrupted
  }
  s_u32UpdateMs = millis();
  vFirmwareConfirm(); // good enough to receive an update
  vRainSave();
}

static void vOnOtaProgress(size_t nCurrent, size_t nTotal) {
  static uint32_t s_u32LastPrintMs = 0;
  (void)nTotal;
  s_u32UpdateMs = millis();
  vWatchdogFeed(); // the whole upload runs inside one handleClient() call
  if (bIntervalElapsed(s_u32LastPrintMs, k_u32SecondMs)) {
    Serial.printf("OTA progress: %u bytes\n", static_cast<unsigned>(nCurrent));
  }
}

static void vOnOtaEnd(bool bSuccess) {
  Serial.println(bSuccess ? "OTA update finished" : "OTA update failed");
  vRainSave(); // ElegantOTA restarts the ESP32 shortly after this
  // New firmware may use another place in memory for these
  vHistoryLogSave();
  vHealthLogSave();
  if (bSuccess) {
    vSetRestartReason(ERestart::FirmwareUpdate);
  }
}

// An update that was started but never sent must not stay open.
static void vCancelIdleUpdate() {
  if (Update.isRunning() && millis() - s_u32UpdateMs >= k_u32UpdateIdleMs) {
    Update.abort();
    Serial.println("OTA update cancelled: nothing was received");
  }
}

void vWebBegin() {
  static bool s_bRegistered = false;
  if (s_bRegistered) {
    vWebAuthStart();
    s_oServer.begin();
    return;
  }
  s_bRegistered = true;
  vWebAuthBegin(s_oServer);
  vWebStatusBegin();
  vWebConfigBegin(s_oServer);
  vWebDebugBegin(s_oServer);
  vWebApiBegin(s_oServer);

  // ElegantOTA itself does not check the login while it receives a file, and shows details of
  // the chip to everyone. So all of its addresses get our own check.
  s_oServer.vGuard([]() { ElegantOTA.begin(&s_oServer); });
  ElegantOTA.onStart(vOnOtaStart);
  ElegantOTA.onProgress(vOnOtaProgress);
  ElegantOTA.onEnd(vOnOtaEnd);
  vWebAuthStart();
  s_oServer.begin();
}

void vWebUpdate() {
  if (bNetworkOnline()) {
    s_oServer.handleClient();
  }
  ElegantOTA.loop();
  vCancelIdleUpdate();
  vWebAuthUpdate();
  vWebConfigUpdate();
}

void vWebStop() { s_oServer.stop(); }
