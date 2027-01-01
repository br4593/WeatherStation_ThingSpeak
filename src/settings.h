#ifndef SETTINGS_H
#define SETTINGS_H

#include <settings_schema.h>

// Loaded once at boot and not changed afterwards: saving restarts the station.
extern TSettings g_stSettings;

void vSettingsBegin();
// Stores the settings that differ from the built-in defaults.
bool bSettingsSave(const TSettings &stSettings);
// Back to the built-in defaults, including the web login from secrets.h.
void vSettingsReset();

// New WiFi details wait here until the next boot tries them once.
bool bPendingWifiSave(const char *szSsid, const char *szPassword);
bool bPendingWifiTake(char (&szSsid)[33], char (&szPassword)[64]);
void vWifiChangeSetFailed(bool bFailed);
bool bWifiChangeFailed();

#endif // SETTINGS_H
