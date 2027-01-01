#include "rain.h"

#include <DFRobot_RainfallSensor.h>
#include <Preferences.h>
#include <Wire.h>
#include <station_logic.h>

#include "config.h"
#include "i2c_bus.h"
#include "local_clock.h"
#include "settings.h"
#include "station.h"

static constexpr char k_szStorageName[] = "rain";
static constexpr char k_szStorageKey[] = "state1";
static constexpr float k_fCounterMaxMm = 10000.0f; // anything above this is a corrupt read

static DFRobot_RainfallSensor_I2C s_oSensor(&Wire);
static CRainTracker s_oTracker;
static TRainState s_stSaved = {0, 0.0f, 0.0f};
static uint32_t s_u32LastSampleMs = 0;
static uint32_t s_u32LastSaveMs = 0;

// The driver returns 0 when a read fails, which would look like a sensor restart
// and count the rain twice. Read the register directly to see the failure.
static bool bReadCounter(float &fCounterMm) {
  uint8_t au8Data[4];
  if (!bI2cReadRegister(k_u8AddressRain, I2C_REG_CUMULATIVE_RAINFALL, au8Data, sizeof(au8Data))) {
    return false;
  }
  const uint32_t u32Raw = static_cast<uint32_t>(au8Data[0]) | static_cast<uint32_t>(au8Data[1]) << 8 |
                          static_cast<uint32_t>(au8Data[2]) << 16 |
                          static_cast<uint32_t>(au8Data[3]) << 24;
  fCounterMm = u32Raw / 10000.0f;
  return fCounterMm <= k_fCounterMaxMm;
}

static void vPowerCycleSensor() {
  digitalWrite(k_u8PinRainPower, LOW);
  delay(k_u32RainPowerOffMs);
  digitalWrite(k_u8PinRainPower, HIGH);
  delay(k_u32RainSettleMs); // the sensor shares the I2C bus: let it settle before any access
  s_oTracker.vCounterCleared();
}

static void vLoad() {
  Preferences oStorage;
  TRainState stState;
  if (!oStorage.begin(k_szStorageName, true)) {
    return; // nothing saved yet
  }
  if (oStorage.getBytes(k_szStorageKey, &stState, sizeof(stState)) == sizeof(stState)) {
    s_oTracker.vRestore(stState);
    s_stSaved = stState;
  }
  oStorage.end();
}

void vRainSave() {
  const TRainState &stState = s_oTracker.stGetState();
  if (stState.u32Day == s_stSaved.u32Day && stState.fTotalMm == s_stSaved.fTotalMm &&
      stState.fLastCounterMm == s_stSaved.fLastCounterMm) {
    return;
  }
  Preferences oStorage;
  if (oStorage.begin(k_szStorageName, false)) {
    if (oStorage.putBytes(k_szStorageKey, &stState, sizeof(stState)) == sizeof(stState)) {
      s_stSaved = stState;
    }
    oStorage.end();
  }
}

void vRainBegin() {
  digitalWrite(k_u8PinRainPower, HIGH);
  pinMode(k_u8PinRainPower, OUTPUT);
  digitalWrite(k_u8PinRainPower, HIGH);
  delay(k_u32RainSettleMs);
  vLoad();
}

void vRainUpdate() {
  if (bIntervalElapsed(s_u32LastSampleMs, k_u32RainSampleMs)) {
    float fCounterMm = 0.0f;
    g_stErrors.bRain = !bReadCounter(fCounterMm);
    if (!g_stErrors.bRain) {
      s_oTracker.vAddCounter(fCounterMm);
    }

    uint32_t u32Today = 0;
    if (bGetLocalDay(u32Today) && s_oTracker.bSetDay(u32Today)) {
      Serial.println("New day: rain total cleared");
      vPowerCycleSensor();
      vRainSave();
    }
    g_stReadings.fRainTodayMm =
        g_stErrors.bRain ? NAN : s_oTracker.stGetState().fTotalMm * g_stSettings.fRainFactor;
  }

  if (bIntervalElapsed(s_u32LastSaveMs, k_u32RainSaveMs)) {
    vRainSave();
  }
}

String strRainFirmwareVersion() { return s_oSensor.getFirmwareVersion(); }
float fRainLastHourMm() { return s_oSensor.getRainfall(1) * g_stSettings.fRainFactor; }
float fRainSensorHours() { return s_oSensor.getSensorWorkingTime(); }
