#ifndef SECRETS_CHECK_H
#define SECRETS_CHECK_H

// Include this instead of secrets.h: it stops the build when the login is missing.
#include "secrets.h"

static_assert(sizeof(OTA_USER) > 1, "secrets.h: OTA_USER is blank, updates would need no login");
static_assert(sizeof(OTA_PASS) > 1, "secrets.h: OTA_PASS is blank, updates would need no login");
static_assert(sizeof(WIFI_CONFIG_PASS) == 1 || sizeof(WIFI_CONFIG_PASS) > 8,
              "secrets.h: WIFI_CONFIG_PASS needs at least 8 characters");

static_assert(sizeof(OTA_USER) <= 33 && sizeof(WIFI_CONFIG_AP) <= 33,
              "secrets.h: OTA_USER and WIFI_CONFIG_AP can have 32 characters at most");
static_assert(sizeof(OTA_PASS) <= 65 && sizeof(WIFI_CONFIG_PASS) <= 64,
              "secrets.h: a password is too long");

#endif // SECRETS_CHECK_H
