#ifndef WEB_DEBUG_H
#define WEB_DEBUG_H

#include <WebServer.h>

// Adds the /debug page, behind the web login: live sensor values, maintenance mode, and
// calibration that applies without a restart.
void vWebDebugBegin(WebServer &oServer);

#endif // WEB_DEBUG_H
