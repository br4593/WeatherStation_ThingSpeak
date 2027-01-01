#ifndef SECRETS_H
#define SECRETS_H

// Copy this file to secrets.h and fill it in. Git ignores secrets.h.
//
// These are only defaults: values saved on the /config page replace them, also
// after new firmware is installed. Only OTA_USER and OTA_PASS are required.

// ThingSpeak channel number (digits, no quotes) and its write API key
#define TS_CH
#define WRITE_TS_API_KEY ""

// Login for /sensors, /config and /update
#define OTA_USER ""
#define OTA_PASS ""

// Access point opened for WiFi setup. The password needs at least 8 characters.
#define WIFI_CONFIG_AP ""
#define WIFI_CONFIG_PASS ""

#endif // SECRETS_H
