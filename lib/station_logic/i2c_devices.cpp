#include "i2c_devices.h"

bool bI2cHasChipId(uint8_t u8Address) { return u8Address == 0x76 || u8Address == 0x77; }

static TI2cDevice stBosch(int nChipId) {
  switch (nChipId) {
  case k_u8ChipIdBme280: return {"BME280 pressure sensor", "a_bme", true, true};
  case 0x56:
  case 0x57:
  case 0x58: return {"BMP280 pressure sensor (not a BME280)", nullptr, false, true};
  case 0x61: return {"BME680 or BME688 air quality sensor", nullptr, false, true};
  case 0x55: return {"BMP180 pressure sensor", nullptr, false, true};
  default: return {"Pressure sensor of an unknown type", nullptr, false, false};
  }
}

TI2cDevice stI2cIdentify(uint8_t u8Address, int nChipId) {
  if (bI2cHasChipId(u8Address)) {
    return stBosch(nChipId);
  }
  if (u8Address >= 0x48 && u8Address <= 0x4B) {
    return {"ADS1115 converter for the wind sensors", "a_ads", true, false};
  }
  static const struct {
    uint8_t u8First;
    uint8_t u8Last;
    TI2cDevice stDevice;
  } s_astKnown[] = {
      {0x1D, 0x1D, {"Rain gauge", nullptr, true, false}},
      {0x44, 0x45, {"SHT31 temperature and humidity sensor", "a_sht", true, false}},
      {0x10, 0x10, {"VEML7700 light sensor", nullptr, false, false}},
      {0x23, 0x23, {"BH1750 light sensor", nullptr, false, false}},
      {0x20, 0x27, {"Input/output expander", nullptr, false, false}},
      {0x29, 0x29, {"TSL2591 light or VL53L0X distance sensor", nullptr, false, false}},
      {0x38, 0x38, {"AHT20 temperature and humidity sensor", nullptr, false, false}},
      {0x39, 0x39, {"TSL2561 light sensor", nullptr, false, false}},
      {0x3C, 0x3D, {"OLED display", nullptr, false, false}},
      {0x40, 0x40, {"INA219 power meter or HTU21D humidity sensor", nullptr, false, false}},
      {0x50, 0x57, {"EEPROM memory", nullptr, false, false}},
      {0x59, 0x59, {"SGP40 air quality sensor", nullptr, false, false}},
      {0x5C, 0x5C, {"BH1750 light or AM2320 humidity sensor", nullptr, false, false}},
      {0x61, 0x61, {"SCD30 CO2 sensor", nullptr, false, false}},
      {0x62, 0x62, {"SCD40 or SCD41 CO2 sensor", nullptr, false, false}},
      {0x68, 0x68, {"DS3231 clock or MPU6050 motion sensor", nullptr, false, false}},
      {0x69, 0x69, {"SPS30 dust sensor", nullptr, false, false}},
      {0x70, 0x75, {"I2C multiplexer", nullptr, false, false}},
  };
  for (const auto &stKnown : s_astKnown) {
    if (u8Address >= stKnown.u8First && u8Address <= stKnown.u8Last) {
      return stKnown.stDevice;
    }
  }
  return {"Unknown device", nullptr, false, false};
}
