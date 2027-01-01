#ifndef SETTINGS_H
#define SETTINGS_H

#include <settings_schema.h>

// Loaded at boot. Afterwards only the calibration on the /debug page changes it; saving
// on the /config page restarts the station.
extern TSettings g_stSettings;

void vSettingsBegin();
// False until a web password was chosen in the setup portal.
bool bSetupDone();
// Stores the settings that differ from the built-in defaults.
bool bSettingsSave(const TSettings &stSettings);
// Back to the built-in defaults. The first setup must then be done again.
void vSettingsReset();

// New WiFi details wait here until the next boot tries them once.
bool bPendingWifiSave(const char *szSsid, const char *szPassword);
bool bPendingWifiTake(char (&szSsid)[33], char (&szPassword)[64]);
void vWifiChangeSetFailed(bool bFailed);
bool bWifiChangeFailed();

#endif // SETTINGS_H
