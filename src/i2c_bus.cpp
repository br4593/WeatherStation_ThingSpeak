#include "i2c_bus.h"

#include <Wire.h>

#include "config.h"

void vI2cBegin() { Wire.begin(k_u8PinSda, k_u8PinScl, k_u32I2cClockHz); }

bool bI2cProbe(uint8_t u8Address) { return bI2cWrite(u8Address, nullptr, 0); }

bool bI2cWrite(uint8_t u8Address, const uint8_t *pu8Data, size_t nLength) {
  Wire.beginTransmission(u8Address);
  if (nLength > 0) {
    Wire.write(pu8Data, nLength);
  }
  return Wire.endTransmission() == 0;
}

bool bI2cReadRegister(uint8_t u8Address, uint8_t u8Register, uint8_t *pu8Data, size_t nLength) {
  if (!bI2cWrite(u8Address, &u8Register, 1)) {
    return false;
  }
  if (Wire.requestFrom(u8Address, nLength) != nLength) {
    return false;
  }
  return Wire.readBytes(pu8Data, nLength) == nLength;
}
