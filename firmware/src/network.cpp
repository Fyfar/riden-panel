#ifdef ARDUINO
#include "network.h"
#include <DNSServer.h>
#include "board.h"
#include "page.h"
#include "secrets_or_none.h"
#include "storage.h"

const uint32_t GIVE_UP_MS = 180000;    // without Wi-Fi for this long: open setup. A router needs a while after a power cut
const uint32_t OPEN_MS = 600000;       // then close it and only look for the known network, and so on
const uint32_t TRY_MS = 20000;         // for one attempt to join
const uint32_t QUICK_MS = 8000;        // for the place of the last time, including an address from the router
const uint32_t RETRY_MS = 60000;       // between attempts with the known network while setup is open
const uint32_t GOODBYE_MS = 30000;     // time to read the new address after joining
const uint32_t RETURN_MS = 15000;      // a phone may lose the setup network for a moment when the board joins

static AsyncWebServer *web;
static std::unique_ptr<DNSServer> dns;
static Wifi known, wanted;
static char name[24];
static SetupPass own;
static TxPower tx;
static uint8_t other;  // dBm in use instead of the chosen power, 0 = none
static String networks;
static enum { IDLE, ASKED, TRYING, JOINED, FAILED } state;  // of a network chosen on the setup page
static const char *problem = "";
static bool quick, noted;  // joining, or joined, only at the place of the last time; this start's place is stored
static bool setupOpen, automatic, passChanged, looking, scanAsked;
static uint32_t openedAt, triedAt, joinedAt, seenAt, changedAt;

static bool joined() { return WiFi.status() == WL_CONNECTED && uint32_t(WiFi.localIP()); }
bool wifiJoined() { return joined(); }
static int power() { return other ? other : tx.dbm; }
static void applyTx() { radioPower(power()); }
static void join(const Wifi &w, const Spot *at = nullptr) {
  WiFi.disconnect();
  WiFi.begin(w.ssid, w.pass, at ? at->channel : 0, at ? at->bssid : nullptr);
  radioStarted(power());
  quick = at;
  triedAt = millis();
  looking = true;
}
static void note() {  // once per start: with several access points it may change often, and each change wears the flash
  Spot p;
  const uint8_t *at = WiFi.BSSID();
  if (!at) return;  // an ESP32 that has just lost it again
  memcpy(p.bssid, at, sizeof p.bssid);
  p.channel = WiFi.channel();
  storeSpot(p);
  noted = true;
}
static void rest() {  // looking for a network disturbs whoever is connected to setup
  radioRest();
  WiFi.disconnect();
  triedAt = millis();
  looking = false;
}

const char *setupName() { return setupOpen ? name : ""; }

const char *setupPass() { return own.pass; }
bool setSetupPass(const String &p) {
  if (p.length() < 8 || p.length() > 63) return false;  // the limits of WPA2
  for (char ch : p)
    if (ch < ' ' || ch > '~' || ch == '"' || ch == '\\') return false;  // the last two would need care in the JSON
  strlcpy(own.pass, p.c_str(), sizeof own.pass);
  storeSetupPass(own);
  changedAt = millis();
  passChanged = true;
  return true;
}
int txPower() { return tx.dbm; }
bool txFull() { return other == 20; }
bool setTxPower(int dbm) {
  if (dbm < 8 || dbm > 20) return false;
  tx.dbm = dbm;
  storeTxPower(tx);
  other = 0;
  applyTx();
  return true;
}
String address() { return (joined() ? WiFi.localIP() : WiFi.softAPIP()).toString(); }

// Too much can be the reason as well on a small ESP32, so there full power, the lowest and the chosen one take turns.
static void otherPower() {
#ifdef ESP8266
  other = 20;
#else
  if (!other && tx.dbm < 20) other = 20;
  else other = other != TX_DEFAULT && tx.dbm > TX_DEFAULT ? TX_DEFAULT : 0;
#endif
}

static void closeSetup();
static void openNetwork(bool byItself) {
  openedAt = millis();
  automatic = byItself;
  state = IDLE;
  if (setupOpen) return;
  setupOpen = scanAsked = true;
  if (!joined()) rest();
  WiFi.mode(WIFI_AP_STA);
  // Too little power may be why the Wi-Fi is gone, and then nobody could reach the setting any more.
  if (byItself) otherPower();
  applyTx();
  if (!WiFi.softAP(name, own.pass)) return closeSetup();  // tried again later
  dns.reset(new DNSServer);
  dns->start(53, "*", WiFi.softAPIP());  // every name leads here
}
void openSetup() { openNetwork(false); }

static void closeSetup() {
  setupOpen = false;
  state = IDLE;
  dns.reset();
  networks = String();
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_STA);
  applyTx();
  seenAt = millis();
  if (!joined() && known.ssid[0]) join(known);
}

void networkBegin() {
  snprintf(name, sizeof name, "Riden-Panel-%04X", unsigned(chipId() & 0xFFFF));
  WiFi.persistent(false);  // kept in storage.cpp; the chip's own copy would wear out the flash
  radioBegin("riden");
  WiFi.setAutoReconnect(true);  // the chip itself tries again after a loss
  loadSetupPass(own);
  loadTxPower(tx);
  if (tx.dbm < 8 || tx.dbm > 20) tx.dbm = TX_DEFAULT;
  applyTx();
  if (!loadWifi(known)) {
    strlcpy(known.ssid, WIFI_SSID, sizeof known.ssid);
    strlcpy(known.pass, WIFI_PASS, sizeof known.pass);
  }
  Spot last;
  if (known.ssid[0]) join(known, loadSpot(last) ? &last : nullptr);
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
    networks += ',' + String(WiFi.RSSI(k)) + ',' + (WiFi.encryptionType(k) == OPEN_NETWORK ? '0' : '1') + ']';
  }
  networks += ']';
  WiFi.scanDelete();
}

static void failed(const char *why) {
  state = FAILED;
  problem = why;
#ifndef ESP8266
  if (strcmp(why, "password")) otherPower();  // for the next attempt; join() applies it
#endif
  if (known.ssid[0]) join(known);
  else rest();
}

static bool added;
static void addRoutes();

void networkLoop() {
  if (joined()) {
    seenAt = millis();
    if (!noted) note();
  } else if (quick && !setupOpen && millis() - triedAt > 1000) {
    // Not there any more: another access point, or lost since. From here on any with the right name will do.
    if (WiFi.status() == WL_NO_SSID_AVAIL || (millis() - triedAt > QUICK_MS && millis() - seenAt > QUICK_MS)) join(known);
  }
  if (!setupOpen) {
    if (millis() - seenAt > GIVE_UP_MS) openNetwork(true);
    return;
  }
  if (!added) addRoutes();
  dns->processNextRequest();
  if (passChanged && millis() - changedAt > 1000) {  // after the answer; everyone on it has to join again
    passChanged = false;
    WiFi.softAP(name, own.pass);
  }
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
        noted = false;
#ifndef ESP8266
        if (other) setTxPower(other);  // the chosen one did not work, so the next start needn't try it again
#endif
        state = JOINED;
        joinedAt = millis();
      } else if (passwordRefused()) failed("password");
      else if (tried > TRY_MS) failed(WiFi.status() == WL_NO_SSID_AVAIL ? "missing" : "unknown");
      return;
    case JOINED:
      if (millis() - joinedAt > (WiFi.softAPgetStationNum() ? GOODBYE_MS : RETURN_MS)) closeSetup();
      return;
    default: break;
  }
  if (scanAsked && found == WIFI_SCAN_FAILED) {
    scanAsked = false;
#ifndef ESP8266
    if (!joined()) rest();  // no scan while it is connecting
#endif
    WiFi.scanNetworks(true);
  }
  if (!known.ssid[0]) return;  // nothing to go back to
  bool guest = WiFi.softAPgetStationNum();
  bool over = millis() - openedAt > OPEN_MS;
  // Without the known Wi-Fi this is the only way in, so it stays while someone uses it.
  if (joined() ? over || (automatic && !guest) : over && !guest) closeSetup();
  else if (joined()) return;
  else if (looking && tried > TRY_MS) rest();
  else if (!looking && tried > (guest ? OPEN_MS : RETRY_MS)) join(known);
}

bool viaSetup(AsyncWebServerRequest *r) { return setupOpen && r->client()->localIP() == WiFi.softAPIP(); }

static void sendSetupPage(AsyncWebServerRequest *r) {
  auto *res = r->beginResponse(200, "text/html; charset=utf-8", SETUP_PAGE, sizeof SETUP_PAGE);
  res->addHeader("Content-Encoding", "gzip");
  res->addHeader("Cache-Control", "no-store");
  r->send(res);
}

// Added when setup opens for the first time: most boards never need them again, and each takes memory.
static void addRoutes() {
  added = true;
  auto send = [](AsyncWebServerRequest *r, int code, const String &body, const char *type = "application/json") {
    auto *res = r->beginResponse(code, type, body);
    res->addHeader("Cache-Control", "no-store");
    r->send(res);
  };
  web->on("/setup", HTTP_GET, sendSetupPage).setFilter(viaSetup);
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
    openedAt = millis();
    state = ASKED;
    send(r, 200, "ok", "text/plain");
  }).setFilter(viaSetup);
}

void toSetup(AsyncWebServerRequest *r) { r->redirect("http://" + WiFi.softAPIP().toString() + "/setup"); }

void networkRoutes(AsyncWebServer &server) {
  web = &server;
  // Phones look for the internet after joining; sent here, they open the setup page by themselves.
  web->onNotFound([](AsyncWebServerRequest *r) {
    if (viaSetup(r)) toSetup(r);
    else r->send(404, "text/plain", "not found");
  });
#ifndef ESP8266
  addRoutes();  // later the other task may be going through the list
#endif
}
#endif
