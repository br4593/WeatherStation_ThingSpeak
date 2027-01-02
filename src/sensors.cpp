#include "sensors.h"

#include <Adafruit_BME280.h>
#include <Adafruit_SHT31.h>
#include <jump_filter.h>

#include "config.h"
#include "i2c_bus.h"
#include "local_clock.h"
#include "settings.h"
#include "station.h"
#include "station_health.h"
#include "station_mode.h"
#include "uploader.h"

static constexpr uint8_t k_u8AdcRegConversion = 0x00;
static constexpr uint8_t k_u8AdcRegConfig = 0x01;
static constexpr uint16_t k_u16AdcReady = 0x8000; // write: start, read: conversion finished
// Channel 0 to GND, +/-6.144 V, single shot, 128 samples/s, comparator off
static constexpr uint16_t k_u16AdcConfig = k_u16AdcReady | 0x4000 | 0x0100 | 0x0080 | 0x0003;
static constexpr float k_fAdcVoltsPerBit = 6.144f / 32768.0f;

static constexpr float k_fPressureMinPa = 30000.0f; // BME280 measuring range
static constexpr float k_fPressureMaxPa = 110000.0f;

static Adafruit_SHT31 s_oSht31;
static Adafruit_BME280 s_oBme280;
static uint32_t s_u32LastCheckMs = 0;
static uint32_t s_u32LastClimateMs = 0;
static bool s_bClimateDue = true;
// More than the weather changes between two readings. A larger step must be confirmed.
static CJumpFilter s_oTemperatureFilter(5.0f); // C
static CJumpFilter s_oPressureFilter(5.0f);    // hPa
static bool s_bJumpCheck = false;

static bool bAdcReadRegister(uint8_t u8Register, uint16_t &u16Value) {
  uint8_t au8Data[2];
  if (!bI2cReadRegister(g_stSettings.u32AddressAds1115, u8Register, au8Data, sizeof(au8Data))) {
    return false;
  }
  u16Value = static_cast<uint16_t>(au8Data[0] << 8 | au8Data[1]);
  return true;
}

static bool bAdcConvert(uint8_t u8Channel, int16_t &n16Raw) {
  const uint16_t u16Config = k_u16AdcConfig | static_cast<uint16_t>(u8Channel << 12);
  const uint8_t au8Command[] = {k_u8AdcRegConfig, static_cast<uint8_t>(u16Config >> 8),
                                static_cast<uint8_t>(u16Config & 0xFF)};
  if (!bI2cWrite(g_stSettings.u32AddressAds1115, au8Command, sizeof(au8Command))) {
    return false;
  }

  const uint32_t u32StartMs = millis();
  uint16_t u16Value = 0;
  do {
    delay(2);
    if (!bAdcReadRegister(k_u8AdcRegConfig, u16Value)) {
      return false;
    }
    if (u16Value & k_u16AdcReady) {
      if (!bAdcReadRegister(k_u8AdcRegConversion, u16Value)) {
        return false;
      }
      n16Raw = static_cast<int16_t>(u16Value);
      return true;
    }
  } while (millis() - u32StartMs < k_u32AdcTimeoutMs);
  return false;
}

bool bReadAdcVolts(uint8_t u8Channel, float &fVolts) {
  int16_t n16Raw = 0;
  if (g_stErrors.bAds1115 || u8Channel > 3) {
    return false;
  }
  if (!bAdcConvert(u8Channel, n16Raw)) {
    g_stErrors.bAds1115 = true;
    Serial.println("ADS1115 read failed");
    return false;
  }
  fVolts = n16Raw * k_fAdcVoltsPerBit;
  return true;
}

// The probe also keeps the BME280 driver from waiting on a sensor that is absent.
static bool bStartSht31() {
  return bI2cProbe(g_stSettings.u32AddressSht31) && s_oSht31.begin(g_stSettings.u32AddressSht31);
}
static bool bStartBme280() {
  return bI2cProbe(g_stSettings.u32AddressBme280) && s_oBme280.begin(g_stSettings.u32AddressBme280);
}

// A sensor that is not fitted keeps its error flag, so nothing reads it.
static void vProbeSensors() {
  const uint8_t u8Fitted = u8SensorsFitted();
  if (u8Fitted & k_u8SensorWind) {
    g_stErrors.bAds1115 = !bI2cProbe(g_stSettings.u32AddressAds1115);
  }
  if (u8Fitted & k_u8SensorClimate) {
    g_stErrors.bSht31 =
        g_stErrors.bSht31 ? !bStartSht31() : !bI2cProbe(g_stSettings.u32AddressSht31);
  }
  if (u8Fitted & k_u8SensorPressure) {
    g_stErrors.bBme280 =
        g_stErrors.bBme280 ? !bStartBme280() : !bI2cProbe(g_stSettings.u32AddressBme280);
  }
}

static void vCheckSensors() {
  if (!bMeasuring()) {
    return;
  }
  const bool bSht31WasDown = g_stErrors.bSht31;
  const bool bBme280WasDown = g_stErrors.bBme280;

  vProbeSensors();
  const bool bAnyFitted = (u8SensorsFitted() & ~k_u8SensorRain) != 0;
  if (bAnyFitted && g_stErrors.bAds1115 && g_stErrors.bSht31 && g_stErrors.bBme280) {
    vI2cRecover(); // all at once points to the bus, not to the sensors
    vProbeSensors();
  }

  if ((bSht31WasDown && !g_stErrors.bSht31) || (bBme280WasDown && !g_stErrors.bBme280)) {
    s_bClimateDue = true; // recovered: do not wait for the next interval
  }
  if (const uint8_t u8Failing = u8SensorsFailing()) {
    Serial.printf("Sensor errors: ADS1115=%d SHT31=%d BME280=%d rain=%d\n",
                  (u8Failing & k_u8SensorWind) != 0, (u8Failing & k_u8SensorClimate) != 0,
                  (u8Failing & k_u8SensorPressure) != 0, (u8Failing & k_u8SensorRain) != 0);
  }
}

TRawClimate stSensorsReadRaw() {
  TRawClimate stRaw = {NAN, NAN, NAN};
  if (!g_stErrors.bSht31 && !s_oSht31.readBoth(&stRaw.fTemperatureC, &stRaw.fHumidityPct)) {
    g_stErrors.bSht31 = true;
  }
  if (!g_stErrors.bBme280) {
    const float fPressurePa = s_oBme280.readPressure();
    if (fPressurePa >= k_fPressureMinPa && fPressurePa <= k_fPressureMaxPa) { // false for NAN
      stRaw.fPressureHpa = fPressurePa / 100.0f;
    } else {
      g_stErrors.bBme280 = true;
    }
  }
  return stRaw;
}

void vSensorsCorrect(const TRawClimate &stRaw, TReadings &stReadings) {
  // NAN stays NAN
  stReadings.fTemperatureC = stRaw.fTemperatureC + g_stSettings.fTemperatureOffsetC;
  stReadings.fHumidityPct =
      isfinite(stRaw.fHumidityPct)
          ? constrain(stRaw.fHumidityPct + g_stSettings.fHumidityOffsetPct, 0.0f, 100.0f)
          : NAN;
  stReadings.fPressureHpa = s_oBme280.seaLevelForAltitude(
      g_stSettings.fAltitudeM, stRaw.fPressureHpa + g_stSettings.fPressureOffsetHpa);
}

static void vReadClimate() {
  TRawClimate stRaw = stSensorsReadRaw();
  stRaw.fTemperatureC = s_oTemperatureFilter.fFilter(stRaw.fTemperatureC);
  stRaw.fPressureHpa = s_oPressureFilter.fFilter(stRaw.fPressureHpa);
  vSensorsCorrect(stRaw, g_stReadings);
  for (CJumpFilter *poFilter : {&s_oTemperatureFilter, &s_oPressureFilter}) {
    if (poFilter->bTakeWrongJump()) {
      Serial.println("A jump in the temperature or pressure was wrong, and was dropped");
      vHealthLogJump();
    }
  }
  s_bJumpCheck = s_oTemperatureFilter.bUnconfirmed() || s_oPressureFilter.bUnconfirmed();
  if (s_bJumpCheck) {
    return; // the values are the previous ones: nothing new to upload
  }
  if (isfinite(g_stReadings.fTemperatureC) || isfinite(g_stReadings.fHumidityPct)) {
    vMarkMeasured(g_stReadings.oClimateTime);
  }
  if (isfinite(g_stReadings.fPressureHpa)) {
    vMarkMeasured(g_stReadings.oPressureTime);
  }
  vUploadMarkClimate();
}

void vSensorsRecheck() {
  s_u32LastCheckMs = millis();
  vCheckSensors();
}

void vSensorsRestart() {
  g_stErrors.bAds1115 = g_stErrors.bSht31 = g_stErrors.bBme280 = true;
  vSensorsRecheck();
}

void vSensorsStop() {
  g_stErrors.bAds1115 = g_stErrors.bSht31 = g_stErrors.bBme280 = true;
  vSensorsCorrect(stSensorsReadRaw(), g_stReadings); // all NAN
}

void vSensorsRefresh() { s_bClimateDue = true; }

void vSensorsBegin() {
  vI2cBegin();
  vCheckSensors();
}

void vSensorsUpdate() {
  if (bIntervalElapsed(s_u32LastCheckMs, k_u32SensorCheckMs)) {
    vCheckSensors();
  }
  const uint32_t u32IntervalMs = g_stSettings.u32ClimateMinutes * k_u32MinuteMs;
  if (bIntervalElapsed(s_u32LastClimateMs, u32IntervalMs) || s_bClimateDue ||
      (s_bJumpCheck && millis() - s_u32LastClimateMs >= k_u32JumpCheckMs)) {
    s_bClimateDue = false;
    s_u32LastClimateMs = millis();
    vReadClimate();
  }
}
