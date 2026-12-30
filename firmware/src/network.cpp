#ifdef ARDUINO
#include "network.h"
#include <DNSServer.h>
#include <ESP8266WiFi.h>
#include "page.h"
#include "secrets_or_none.h"
#include "storage.h"

const uint32_t GIVE_UP_MS = 180000;    // a router needs a while after a power cut
const uint32_t TRY_MS = 20000;         // for one attempt with a new network
const uint32_t RETRY_MS = 60000;       // looking for the known network while setup is open
const uint32_t OPEN_MS = 600000;       // setup opened from the panel
const uint32_t GOODBYE_MS = 30000;     // time to read the new address after joining

static AsyncWebServer *web;
static std::unique_ptr<DNSServer> dns;
static Wifi known, wanted;
static char name[24];
static String networks;
static enum { IDLE, ASKED, TRYING, JOINED, FAILED } state;  // of a network chosen on the setup page
static const char *problem = "";
static bool open, scanAsked, wasJoined;
static uint32_t openedAt, triedAt, joinedAt;

static bool joined() { return WiFi.status() == WL_CONNECTED && WiFi.localIP().isSet(); }
static void join(const Wifi &w) {
  WiFi.disconnect();
  WiFi.begin(w.ssid, w.pass);
  triedAt = millis();
}

const char *setupName() { return open ? name : ""; }

void openSetup() {
  openedAt = millis();
  state = IDLE;
  if (open) return;
  open = scanAsked = true;
  WiFi.mode(WIFI_AP_STA);
  WiFi.softAP(name);
  dns.reset(new DNSServer);
  dns->start(53, "*", WiFi.softAPIP());  // every address leads to the setup page
}

static void closeSetup() {
  open = false;
  state = IDLE;
  dns.reset();
  networks = String();
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_STA);
}

void networkBegin() {
  snprintf(name, sizeof name, "Riden-Panel-%04X", unsigned(ESP.getChipId() & 0xFFFF));
  WiFi.mode(WIFI_STA);
  WiFi.setSleepMode(WIFI_NONE_SLEEP);
  WiFi.hostname("riden");
  if (!loadWifi(known)) {
    strlcpy(known.ssid, WIFI_SSID, sizeof known.ssid);
    strlcpy(known.pass, WIFI_PASS, sizeof known.pass);
  }
  if (known.ssid[0]) join(known);
  else openSetup();
}

// Names are chosen by strangers, so nothing in them may break the JSON.
static void quote(String &out, const String &s) {
  out += '"';
  for (char ch : s) {
    if (ch == '"' || ch == '\\') out += '\\';
    if (uint8_t(ch) >= ' ') out += ch;
  }
  out += '"';
}

static void listNetworks(int n) {
  networks = "[";
  for (int k = 0; k < n && networks.length() < 1500; k++) {
    bool better = WiFi.SSID(k).isEmpty();  // hidden, or the same name with a stronger signal
    for (int j = 0; j < n; j++)
      better |= j != k && WiFi.SSID(j) == WiFi.SSID(k) && (WiFi.RSSI(j) > WiFi.RSSI(k) || (WiFi.RSSI(j) == WiFi.RSSI(k) && j < k));
    if (better) continue;
    if (networks.length() > 1) networks += ',';
    networks += '[';
    quote(networks, WiFi.SSID(k));
    networks += ',' + String(WiFi.RSSI(k)) + ',' + (WiFi.encryptionType(k) == ENC_TYPE_NONE ? '0' : '1') + ']';
  }
  networks += ']';
  WiFi.scanDelete();
}

static void failed(const char *why) {
  state = FAILED;
  problem = why;
  if (known.ssid[0]) join(known);
  else WiFi.disconnect();
}

static void addRoutes();

void networkLoop() {
  if (joined()) wasJoined = true;
  if (!open) {
    if (!wasJoined && millis() > GIVE_UP_MS) openSetup();
    return;
  }
  static bool added;
  if (!added) addRoutes(), added = true;
  dns->processNextRequest();
  int found = WiFi.scanComplete();
  if (found >= 0) listNetworks(found);
  uint32_t tried = millis() - triedAt;
  switch (state) {
    case ASKED:
      state = TRYING;
      join(wanted);
      return;
    case TRYING:
      if (tried < 1000) return;  // the status is still the old one
      if (joined()) {
        known = wanted;
        storeWifi(known);
        state = JOINED;
        joinedAt = millis();
      } else if (WiFi.status() == WL_WRONG_PASSWORD) failed("password");
      else if (tried > TRY_MS) failed(WiFi.status() == WL_NO_SSID_AVAIL ? "missing" : "unknown");
      return;
    case JOINED:
      if (millis() - joinedAt > GOODBYE_MS) closeSetup();
      return;
    default: break;
  }
  if (scanAsked && found == WIFI_SCAN_FAILED) {
    scanAsked = false;
    WiFi.scanNetworks(true);
  }
  if (joined()) {  // opened from the panel, or the router is back
    if (millis() - openedAt > OPEN_MS) closeSetup();
  } else if (known.ssid[0] && tried > RETRY_MS && !WiFi.softAPgetStationNum()) join(known);  // it disturbs whoever is connected
}

// The board answers to its home address on the setup network too, so the sender counts as well.
bool fromSetup(const IPAddress &local, const IPAddress &remote) {
  uint32_t ap = WiFi.softAPIP(), mask = IPAddress(255, 255, 255, 0);
  return open && (uint32_t(local) == ap || (uint32_t(remote) & mask) == (ap & mask));
}

void sendSetupPage(AsyncWebServerRequest *r) {
  auto *res = r->beginResponse(200, "text/html; charset=utf-8", SETUP_PAGE, sizeof SETUP_PAGE);
  res->addHeader("Content-Encoding", "gzip");
  res->addHeader("Cache-Control", "no-store");
  r->send(res);
}

// Added when setup opens for the first time: most boards never need them again, and each takes memory.
static void addRoutes() {
  auto send = [](AsyncWebServerRequest *r, int code, const String &body, const char *type = "application/json") {
    auto *res = r->beginResponse(code, type, body);
    res->addHeader("Cache-Control", "no-store");
    r->send(res);
  };
  web->on("/networks", HTTP_GET, [send](AsyncWebServerRequest *r) {
    if (r->hasParam("again")) networks = String(), scanAsked = true;
    send(r, 200, networks.isEmpty() ? String("[]") : networks);
  }).setFilter(viaSetup);
  web->on("/status", HTTP_GET, [send](AsyncWebServerRequest *r) {
    static const char *const NAME[] = {"idle", "trying", "trying", "joined", "failed"};
    send(r, 200, String("{\"state\":\"") + NAME[state] + "\",\"problem\":\"" + problem + "\",\"ip\":\"" + (state == JOINED ? WiFi.localIP().toString() : String()) + "\"}");
  }).setFilter(viaSetup);
  web->on("/join", HTTP_POST, [send](AsyncWebServerRequest *r) {
    String ssid = r->hasParam("ssid", true) ? r->getParam("ssid", true)->value() : String();
    String pass = r->hasParam("pass", true) ? r->getParam("pass", true)->value() : String();
    // The header can't be added by other websites.
    if (r->header("X-Panel") != "1" || ssid.isEmpty() || ssid.length() > 32 || pass.length() > 64) return send(r, 400, "no", "text/plain");
    if (state == ASKED || state == TRYING) return send(r, 409, "busy", "text/plain");
    wanted = Wifi();
    strlcpy(wanted.ssid, ssid.c_str(), sizeof wanted.ssid);
    strlcpy(wanted.pass, pass.c_str(), sizeof wanted.pass);
    problem = "";
    state = ASKED;
    send(r, 200, "ok", "text/plain");
  }).setFilter(viaSetup);
}

void networkRoutes(AsyncWebServer &server) {
  web = &server;
  // Phones look for the internet after joining; sent here, they open the setup page by themselves.
  web->onNotFound([](AsyncWebServerRequest *r) {
    if (viaSetup(r)) r->redirect("http://" + WiFi.softAPIP().toString() + "/");
    else r->send(404, "text/plain", "not found");
  });
}
#endif
