#ifndef SENSORS_H
#define SENSORS_H

#include <stdint.h>

// ADS1115, SHT31 and BME280.
void vSensorsBegin();
// Rechecks the sensors, and reads temperature, humidity and pressure when due.
void vSensorsUpdate();

// Single-ended read with a timeout. A failure sets the ADS1115 error flag, and
// reads are then skipped until the next sensor check succeeds.
bool bReadAdcVolts(uint8_t u8Channel, float &fVolts);

#endif // SENSORS_H
