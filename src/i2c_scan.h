#ifndef I2C_SCAN_H
#define I2C_SCAN_H

#include <Arduino.h>

// Looks for devices on the I2C bus, a few addresses at a time so that measuring goes on.
void vI2cScanStart();
void vI2cScanUpdate();
// Adds "scan" (EI2cScan), "progress" in % and the list "devices" to a JSON object.
enum class EI2cScan : uint8_t { None, Running, Done, BusError };
void vI2cScanAddJson(String &strJson);

#endif // I2C_SCAN_H
