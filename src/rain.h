#ifndef RAIN_H
#define RAIN_H

#include <Arduino.h>

// Keeps the rain total since local midnight. It is stored in flash, so restarts
// do not lose it.
void vRainBegin();
void vRainUpdate();
void vRainSave();

// Extra details for the /sensors page
String strRainFirmwareVersion();
float fRainLastHourMm();
float fRainSensorHours();

#endif // RAIN_H
