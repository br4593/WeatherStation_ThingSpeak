#ifndef LOCAL_CLOCK_H
#define LOCAL_CLOCK_H

#include <Arduino.h>
#include <measure_time.h>
#include <rain_tracker.h>

// Local time from NTP. None of these functions wait for the network.
void vClockSetTimezone(); // call early: the time itself survives a restart, the zone does not
void vClockBegin();
void vClockUpdate();
bool bGetLocalTime(TLocalTime &stLocal); // false until the time is known
String strLocalTime();

void vMarkMeasured(CMeasureTime &oTime); // measured just now
uint32_t u32MeasuredEpoch(CMeasureTime &oTime); // 0 = never, or the time is not known

#endif // LOCAL_CLOCK_H
