#ifndef WEB_API_H
#define WEB_API_H

#include <WebServer.h>

// The read-only API for scripts and other systems: /api/v1/... See docs/API.md.
void vWebApiBegin(WebServer &oServer);

#endif // WEB_API_H
