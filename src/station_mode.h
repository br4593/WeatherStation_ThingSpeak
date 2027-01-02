#ifndef STATION_MODE_H
#define STATION_MODE_H

#include <Arduino.h>
#include <station_state.h>

// Run, maintenance or off, and the state that follows from it and from the sensors.
// Maintenance ends by itself and after a power cut, but not after a restart. Off stays until
// an admin switches the station on again.
void vStationModeBegin(); // call before the sensors start
void vStationModeUpdate();

// Pauses uploads, rain counting and the wind history while someone works on the station.
// Call it again to count the test tips from zero. 0 minutes = at least 15 more minutes.
void vMaintenanceStart(uint32_t u32Minutes);
void vMaintenanceStop(); // does nothing in another mode
bool bMaintenance();
uint32_t u32MaintenanceSecondsLeft();

// Both return false if the choice could not be stored. Then nothing changes.
bool bStationSwitchOff();
bool bStationSwitchOn();

bool bMeasuring(); // false = off: do not touch the sensors
bool bRecording(); // false = off or maintenance: no uploads, averages or totals

// The sensors, as k_u8Sensor... bits
uint8_t u8SensorsFitted();
uint8_t u8SensorsFailing(); // fitted, but without an answer. 0 when the station is off

// For the web pages and the lights
EStationState eStationState();
uint8_t u8StationFailing();   // the sensors that explain the state
uint32_t u32StationSince();   // when the state began, 0 = not known
String strStationReason();    // "" = nothing to tell
const TStateLog &stStateLog(); // kept over restarts, but not over power cuts

#endif // STATION_MODE_H
