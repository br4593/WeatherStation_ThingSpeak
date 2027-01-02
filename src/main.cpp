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
#include "station_health.h"
#include "station_mode.h"
#include "uploader.h"
#include "version.h"
#include "web.h"
#include "wind.h"

static void vPrintReport() {
  Serial.printf("%s | %s | %.1f C, %.1f %%, %.2f hPa | wind %.1f km/h from %.0f deg | "
                "rain %.2f mm | free memory %u\n",
                strLocalTime().c_str(), szStationState(eStationState()), g_stReadings.fTemperatureC,
                g_stReadings.fHumidityPct, g_stReadings.fPressureHpa, g_stReadings.fWindSpeedKmph,
                g_stReadings.fWindDirectionDeg, g_stReadings.fRainTodayMm, ESP.getFreeHeap());
}

static ELedMode eStateLight() {
  switch (eStationState()) {
  case EStationState::ErrOper: return ELedMode::Blink;
  case EStationState::Fault: return ELedMode::FastBlink;
  case EStationState::Maintenance: return ELedMode::DoubleBlink;
  case EStationState::Off: return ELedMode::Flash;
  default: return ELedMode::On;
  }
}

void setup() {
  Serial.begin(115200);
  Serial.printf("Rodoy Family Weather Station %s of %s (%s)\n", k_szVersion, k_szBuildDate,
                k_szBuild);
  vRecordRestartReason();

  vWatchdogBegin();
  vSettingsBegin(); // everything below uses the settings
  vLedsBegin();
  vClockSetTimezone();
  vStationModeBegin(); // before the sensors: they stay off if the station is off
  vRainLogBegin();
  vHistoryLogBegin();
  vHealthLogBegin();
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
  vClockUpdate();
  vSensorsUpdate();
  vWindUpdate();
  vRainUpdate();
  vHistoryLogUpdate();
  vStationModeUpdate();
  vHealthLogUpdate();
  vI2cScanUpdate();
  vUploaderUpdate();
  vSetRedLed(eStateLight());

  if (bIntervalElapsed(s_u32LastReportMs, k_u32SerialReportMs)) {
    vPrintReport();
  }
  if (!s_bFirmwareConfirmed && bNetworkOnline() && millis() >= k_u32ConfirmFirmwareMs) {
    s_bFirmwareConfirmed = true;
    vFirmwareConfirm();
  }
  if (bNetworkOnline() && g_stSettings.u32RestartHours != 0 && !bMaintenance() &&
      millis() >= g_stSettings.u32RestartHours * 60 * k_u32MinuteMs) {
    vRestartStation(ERestart::Routine);
  }
  delay(2);
}
