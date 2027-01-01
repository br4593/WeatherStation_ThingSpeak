#ifndef WIND_H
#define WIND_H

#include <calibration.h>

// Samples speed and direction every second and publishes averages.
void vWindUpdate();
void vWindDiscard(); // forgets the samples since the last average

// Averages the speed sensor's voltage over 10 seconds, to find its volts in calm air.
void vWindZeroStart();
const CSteadySampler &oWindZero();

#endif // WIND_H
