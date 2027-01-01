#ifndef LOCAL_CLOCK_H
#define LOCAL_CLOCK_H

#include <Arduino.h>

// Local time from NTP. None of these functions wait for the network.
void vClockBegin();
void vClockUpdate();
bool bGetLocalDay(uint32_t &u32Day); // YYYYMMDD, false until the time is known
String strLocalTime();

#endif // LOCAL_CLOCK_H
