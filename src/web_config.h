#ifndef WEB_CONFIG_H
#define WEB_CONFIG_H

#include <WebServer.h>

// Adds the /config page, behind the web login.
void vWebConfigBegin(WebServer &oServer);
// Restarts the station shortly after a save, once the reply has been sent.
void vWebConfigUpdate();

#endif // WEB_CONFIG_H
