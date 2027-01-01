#ifndef I2C_BUS_H
#define I2C_BUS_H

#include <Arduino.h>

// Every function returns false on failure and never waits without a limit.
void vI2cBegin();
// Frees a bus that a sensor holds down after an interrupted transfer.
void vI2cRecover();
bool bI2cProbe(uint8_t u8Address);
bool bI2cWrite(uint8_t u8Address, const uint8_t *pu8Data, size_t nLength);
bool bI2cReadRegister(uint8_t u8Address, uint8_t u8Register, uint8_t *pu8Data, size_t nLength);

#endif // I2C_BUS_H
