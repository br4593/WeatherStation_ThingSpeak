#ifndef WEB_AUTH_H
#define WEB_AUTH_H

#include <WebServer.h>

// Admin login and form protection, shared by all pages. Admin mode ends after 15 minutes
// without activity.

// The web server, which can also put the admin login in front of a library's own addresses.
class CStationServer : public WebServer {
public:
  using WebServer::WebServer;
  // Every address that fnRegister adds needs the login, for each part of an upload too.
  void vGuard(const std::function<void()> &fnRegister);
};

void vWebAuthBegin(WebServer &oServer);
// Call before every start of the server: stopping it forgets which headers to keep.
void vWebAuthStart();
void vWebAuthUpdate();

// Register every address with one of these. Public ones may only read: no settings, no
// network details and nothing that changes the station.
void vWebOnPublic(const char *szUri, void (*pHandler)());
// Shows the web page. Without a login the browser goes to the login page first.
void vWebOnAdminPage(const char *szUri);
// For data that pages refresh by themselves, which does not count as activity.
void vWebOnAdminData(const char *szUri, void (*pHandler)());
// For buttons and forms.
void vWebOnAdminAction(const char *szUri, void (*pHandler)());

// The web page, which shows the view that belongs to the address.
void vWebSendPage();
void vWebSendJson(const String &strJson);

// The token proves that a request came from our own page, not from another website.
const char *szWebToken();
bool bWebTokenValid(); // checks the "token" argument

#endif // WEB_AUTH_H
