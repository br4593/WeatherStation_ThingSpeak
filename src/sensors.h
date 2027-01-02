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

// Checks the sensors now instead of waiting for the next check.
void vSensorsRecheck();
// Starts all sensors again, after an address was changed.
void vSensorsRestart();
// Forgets the readings, after the station was switched off.
void vSensorsStop();
// Reads temperature, humidity and pressure again soon, after a calibration.
void vSensorsRefresh();

// Values without any correction. NAN = no reading.
struct TRawClimate {
  float fTemperatureC;
  float fHumidityPct;
  float fPressureHpa;
};
TRawClimate stSensorsReadRaw();
// Applies the corrections from the settings.
struct TReadings;
void vSensorsCorrect(const TRawClimate &stRaw, TReadings &stReadings);

#endif // SENSORS_H
