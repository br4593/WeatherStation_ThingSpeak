#ifndef WEB_AUTH_H
#define WEB_AUTH_H

#include <WebServer.h>

// Web login and form protection, shared by all pages.
void vWebAuthBegin(WebServer &oServer);
// Asks the browser for the login if it is missing. Return from the handler on false.
bool bWebAuthorized();
// The token proves that a request came from our own page, not from another website.
const char *szWebToken();
bool bWebTokenValid(); // checks the "token" argument

#endif // WEB_AUTH_H
