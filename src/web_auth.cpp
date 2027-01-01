#include "web_auth.h"

#include <session.h>
#include <web_page_gz.h>

#include "settings.h"
#include "web_json.h"

static constexpr char k_szCookie[] = "session";

static WebServer *s_pServer = nullptr;
static char s_szToken[k_nSessionIdLength + 1] = "";
static CSessions s_oSessions;
static CLoginGuard s_oGuard;

static void vRandomId(char (&szId)[k_nSessionIdLength + 1]) {
  snprintf(szId, sizeof(szId), "%08lx%08lx%08lx%08lx", (unsigned long)esp_random(),
           (unsigned long)esp_random(), (unsigned long)esp_random(), (unsigned long)esp_random());
}

// The login of the current request, "" = none
static void vReadSessionId(char (&szId)[k_nSessionIdLength + 1]) {
  if (!bCookieGet(s_pServer->header("Cookie").c_str(), k_szCookie, szId, sizeof(szId))) {
    szId[0] = '\0';
  }
}

static bool bIsAdmin(bool bActivity) {
  char szId[k_nSessionIdLength + 1];
  vReadSessionId(szId);
  return s_oSessions.bCheck(szId, millis(), bActivity);
}

static void vSendHeaders() {
  s_pServer->sendHeader("Cache-Control", "no-store");
  s_pServer->sendHeader("X-Frame-Options", "DENY");
  s_pServer->sendHeader("X-Content-Type-Options", "nosniff");
}

static void vGoToLogin() {
  vSendHeaders();
  s_pServer->sendHeader("Location", "/login?next=" + s_pServer->uri());
  s_pServer->send(302, "text/plain", "Log in first");
}

static void vRefuse() {
  vSendHeaders();
  s_pServer->send(401, "text/plain", "Admin mode has ended. Please log in again.");
}

// ---- Protection for a library's own addresses ----

namespace {
class CAdminGate : public RequestHandler {
public:
  explicit CAdminGate(RequestHandler *pInner) : m_pInner(pInner) {}
  bool canHandle(HTTPMethod eMethod, String strUri) override {
    return m_pInner->canHandle(eMethod, strUri);
  }
  bool canUpload(String strUri) override { return m_pInner->canUpload(strUri); }
  bool handle(WebServer &oServer, HTTPMethod eMethod, String strUri) override {
    if (bIsAdmin(true)) {
      return m_pInner->handle(oServer, eMethod, strUri);
    }
    if (strUri == "/update") {
      vGoToLogin();
    } else {
      vRefuse();
    }
    return true;
  }
  // Called for every part of the file, before anything is written.
  void upload(WebServer &oServer, String strUri, HTTPUpload &stUpload) override {
    if (bIsAdmin(true)) {
      m_pInner->upload(oServer, strUri, stUpload);
    }
  }

private:
  RequestHandler *m_pInner;
};
} // namespace

void CStationServer::vGuard(const std::function<void()> &fnRegister) {
  RequestHandler *pLast = _lastHandler;
  fnRegister();
  RequestHandler *pNew = pLast != nullptr ? pLast->next() : _firstHandler;
  while (pNew != nullptr) { // replace each new handler by a gate around it
    RequestHandler *pNext = pNew->next();
    RequestHandler *pGate = new CAdminGate(pNew);
    pGate->next(pNext);
    if (pLast != nullptr) {
      pLast->next(pGate);
    } else {
      _firstHandler = pGate;
    }
    pLast = pGate;
    pNew = pNext;
  }
  _lastHandler = pLast;
}

// ---- Login ----

static void vLoginReply(bool bOk, const char *szMessage) {
  String strJson = "{";
  vAddBool(strJson, "ok", bOk);
  vAddText(strJson, "message", szMessage);
  vWebSendJson(strJson + "}");
}

static void vHandleLogin() {
  const uint32_t u32Now = millis();
  if (s_oGuard.bIsBlocked(u32Now)) {
    vLoginReply(false, "Too many wrong attempts. Please wait a minute.");
    return;
  }
  // Without a password nobody may log in: the setup portal has to set one first.
  const bool bUser = bSecretEquals(g_stSettings.szWebUser, s_pServer->arg("user").c_str());
  const bool bPassword =
      bSecretEquals(g_stSettings.szWebPassword, s_pServer->arg("password").c_str());
  if (!bSetupDone() || !bUser || !bPassword) {
    s_oGuard.vOnFailure(u32Now);
    vLoginReply(false, "The name or password is wrong.");
    return;
  }
  s_oGuard.vOnSuccess();
  char szId[k_nSessionIdLength + 1];
  vRandomId(szId);
  s_oSessions.vOpen(szId, u32Now);
  s_pServer->sendHeader("Set-Cookie", String(k_szCookie) + "=" + szId +
                                          "; Path=/; HttpOnly; SameSite=Strict");
  vLoginReply(true, "Welcome.");
}

static void vHandleLogout() {
  char szId[k_nSessionIdLength + 1];
  vReadSessionId(szId);
  s_oSessions.vClose(szId);
  s_pServer->sendHeader("Set-Cookie", String(k_szCookie) + "=; Path=/; Max-Age=0");
  vLoginReply(true, "Admin mode has ended.");
}

static void vHandleSession() {
  char szId[k_nSessionIdLength + 1];
  vReadSessionId(szId);
  String strJson = "{";
  vAddInteger(strJson, "left",
              static_cast<long>(s_oSessions.u32GetSecondsLeft(szId, millis())));
  vWebSendJson(strJson + "}");
}

void vWebAuthBegin(WebServer &oServer) {
  s_pServer = &oServer;
  vRandomId(s_szToken);
  vWebOnPublic("/login", vWebSendPage);
  s_pServer->on("/login", HTTP_POST, vHandleLogin); // the only public address that takes input
  vWebOnAdminAction("/logout", vHandleLogout);
  vWebOnAdminData("/api/session", vHandleSession);
  vWebOnAdminAction("/api/session", vHandleSession); // the admin is active on a page
}

void vWebAuthStart() {
  static const char *s_aszHeaders[] = {"Cookie"};
  s_pServer->collectHeaders(s_aszHeaders, 1);
}

void vWebAuthUpdate() { s_oSessions.vExpire(millis()); }

// ---- Addresses ----

void vWebOnPublic(const char *szUri, void (*pHandler)()) {
  s_pServer->on(szUri, HTTP_GET, pHandler);
}

void vWebOnAdminPage(const char *szUri) {
  s_pServer->on(szUri, HTTP_GET, []() {
    if (bIsAdmin(true)) {
      vWebSendPage();
    } else {
      vGoToLogin();
    }
  });
}

static void vOnAdmin(const char *szUri, HTTPMethod eMethod, void (*pHandler)()) {
  const bool bActivity = eMethod != HTTP_GET;
  s_pServer->on(szUri, eMethod, [pHandler, bActivity]() {
    if (bIsAdmin(bActivity)) {
      pHandler();
    } else {
      vRefuse();
    }
  });
}

void vWebOnAdminData(const char *szUri, void (*pHandler)()) { vOnAdmin(szUri, HTTP_GET, pHandler); }

void vWebOnAdminAction(const char *szUri, void (*pHandler)()) {
  vOnAdmin(szUri, HTTP_POST, pHandler);
}

// ---- Answers ----

void vWebSendPage() {
  vSendHeaders();
  // A cookie, because the page needs it before it shows its first text.
  const bool bHebrew = g_stSettings.u32Language == static_cast<uint32_t>(ELanguage::Hebrew);
  const bool bEnglish = g_stSettings.u32Language == static_cast<uint32_t>(ELanguage::English);
  s_pServer->sendHeader("Set-Cookie", String("language=") +
                                          (bHebrew ? "he" : bEnglish ? "en" : "browser") +
                                          "; Path=/; SameSite=Strict");
  s_pServer->sendHeader("Content-Encoding", "gzip");
  s_pServer->send_P(200, "text/html", reinterpret_cast<const char *>(k_au8WebPage),
                    sizeof(k_au8WebPage));
}

void vWebSendJson(const String &strJson) {
  vSendHeaders();
  s_pServer->send(200, "application/json", strJson);
}

const char *szWebToken() { return s_szToken; }
bool bWebTokenValid() {
  return s_szToken[0] != '\0' && bSecretEquals(s_szToken, s_pServer->arg("token").c_str());
}
