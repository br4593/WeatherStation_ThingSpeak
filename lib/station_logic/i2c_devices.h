#ifndef I2C_DEVICES_H
#define I2C_DEVICES_H

// Guesses what answers at an I2C address. No hardware access.

#include <stdint.h>

constexpr uint8_t k_u8I2cFirst = 0x08;
constexpr uint8_t k_u8I2cLast = 0x77;

struct TI2cDevice {
  const char *szName;
  const char *szSetting; // the setting that holds its address, nullptr = none
  bool bSupported;       // this firmware can use it
  bool bCertain;         // read from the chip, not guessed from the address
};

// True if the chip has an ID that is safe to read, in register k_u8ChipIdRegister.
constexpr uint8_t k_u8ChipIdRegister = 0xD0;
constexpr uint8_t k_u8ChipIdBme280 = 0x60;
bool bI2cHasChipId(uint8_t u8Address);
// nChipId: the value read, or -1.
TI2cDevice stI2cIdentify(uint8_t u8Address, int nChipId);

#endif // I2C_DEVICES_H
