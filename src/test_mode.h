#ifndef TEST_MODE_H
#define TEST_MODE_H

#include <stdint.h>

// Pauses uploads, rain counting and wind averages while the sensors are checked on the
// /debug page. Ends by itself after 15 minutes, and after a restart.
void vTestModeStart(); // again during a test: counts tips from zero, for another 15 minutes
void vTestModeStop();
void vTestModeUpdate();
bool bTestMode();
uint32_t u32TestSecondsLeft();

#endif // TEST_MODE_H
