#ifndef WIND_H
#define WIND_H

#include <calibration.h>
#include <settings_schema.h>

// Samples speed and direction every second and publishes averages.
void vWindUpdate();
void vWindDiscard(); // forgets the samples since the last average

// Current values from the sensor's voltage, in km/h and degrees. NAN = no reading.
float fWindSpeedFrom(float fVolts, const TSettings &stSettings);
float fWindDirectionFrom(float fVolts, const TSettings &stSettings); // with the correction

// Averages the speed sensor's voltage over 10 seconds, to find its volts in calm air.
void vWindZeroStart();
const CSteadySampler &oWindZero();

#endif // WIND_H
