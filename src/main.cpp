#include <Arduino.h>

#include "config.h"
#include "history_log.h"
#include "i2c_scan.h"
#include "leds.h"
#include "local_clock.h"
#include "network.h"
#include "rain.h"
#include "rain_log.h"
#include "sensors.h"
#include "settings.h"
#include "station.h"
#include "test_mode.h"
#include "uploader.h"
#include "version.h"
#include "web.h"
#include "wind.h"

static void vPrintReport() {
  Serial.printf("%s | %.1f C, %.1f %%, %.2f hPa | wind %.1f km/h from %.0f deg | rain %.2f mm | "
                "free memory %u\n",
                strLocalTime().c_str(), g_stReadings.fTemperatureC, g_stReadings.fHumidityPct,
                g_stReadings.fPressureHpa, g_stReadings.fWindSpeedKmph,
                g_stReadings.fWindDirectionDeg, g_stReadings.fRainTodayMm, ESP.getFreeHeap());
}

void setup() {
  Serial.begin(115200);
  Serial.printf("Rodoy Family Weather Station %s (%s)\n", k_szVersion, k_szBuild);
  vRecordRestartReason();

  vWatchdogBegin();
  vSettingsBegin(); // everything below uses the settings
  vLedsBegin();
  vClockSetTimezone();
  vRainLogBegin();
  vHistoryLogBegin();
  vRainBegin(); // powers the rain sensor, which shares the I2C bus
  vSensorsBegin();
  vNetworkBegin();
  vClockBegin();
  vUploaderBegin();
}

// Nothing here waits for long, except a ThingSpeak upload (usually a few seconds).
void loop() {
  static uint32_t s_u32LastReportMs = 0;
  static bool s_bFirmwareConfirmed = false;

  vWatchdogFeed();
  vNetworkUpdate();
  vWebUpdate();
  vTestModeUpdate();
  vClockUpdate();
  vSensorsUpdate();
  vWindUpdate();
  vRainUpdate();
  vHistoryLogUpdate();
  vI2cScanUpdate();
  vUploaderUpdate();
  vSetRedLed(g_stErrors.bAny() ? ELedMode::Blink : ELedMode::On);

  if (bIntervalElapsed(s_u32LastReportMs, k_u32SerialReportMs)) {
    vPrintReport();
  }
  if (!s_bFirmwareConfirmed && bNetworkOnline() && millis() >= k_u32ConfirmFirmwareMs) {
    s_bFirmwareConfirmed = true;
    vFirmwareConfirm();
  }
  if (bNetworkOnline() && g_stSettings.u32RestartHours != 0 && !bTestMode() &&
      millis() >= g_stSettings.u32RestartHours * 60 * k_u32MinuteMs) {
    vRestartStation("routine restart");
  }
  delay(2);
}
