#include "web_auth.h"

#include "settings.h"

static WebServer *s_pServer = nullptr;
static char s_szToken[33] = "";

void vWebAuthBegin(WebServer &oServer) {
  s_pServer = &oServer;
  snprintf(s_szToken, sizeof(s_szToken), "%08lx%08lx%08lx%08lx", (unsigned long)esp_random(),
           (unsigned long)esp_random(), (unsigned long)esp_random(), (unsigned long)esp_random());
}

bool bWebAuthorized() {
  // Without a password nobody may log in: the setup portal has to set one first.
  if (bSetupDone() && s_pServer->authenticate(g_stSettings.szWebUser, g_stSettings.szWebPassword)) {
    return true;
  }
  s_pServer->requestAuthentication();
  return false;
}

const char *szWebToken() { return s_szToken; }
bool bWebTokenValid() { return s_szToken[0] != '\0' && s_pServer->arg("token") == s_szToken; }
