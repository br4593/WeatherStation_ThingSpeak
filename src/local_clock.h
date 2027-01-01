#ifndef LOCAL_CLOCK_H
#define LOCAL_CLOCK_H

#include <Arduino.h>
#include <rain_tracker.h>

// Local time from NTP. None of these functions wait for the network.
void vClockSetTimezone(); // call early: the time itself survives a restart, the zone does not
void vClockBegin();
void vClockUpdate();
bool bGetLocalTime(TLocalTime &stLocal); // false until the time is known
String strLocalTime();

#endif // LOCAL_CLOCK_H
