#ifdef ARDUINO
#include "http.h"
#include <ESP8266WiFi.h>
#include <ESPAsyncWebServer.h>
#include <vector>
#include "decimals.h"
#include "guard.h"
#include "history.h"
#include "mqtt.h"
#include "network.h"
#include "page.h"  // generated from web/ by tools/build_page.py
#include "scpi.h"
#include "storage.h"
#include "update.h"

// The server runs in the background and never waits for a slow client. Handlers only collect a request; everything that
// needs the supply is a job for the main loop, so nothing on the network can hold up the safety rules.
static AsyncWebServer web(80);
static Supply *s;
static Control *c;
static Log *logger;

struct Reply {
  int code;
  String body;
  const char *type = "text/plain";
};

struct Args {  // the form fields of a request
  std::vector<std::pair<String, String>> all;
  bool has(const char *name) const {
    for (auto &p : all) if (p.first == name) return true;
    return false;
  }
  String get(const char *name) const {
    for (auto &p : all) if (p.first == name) return p.second;
    return "";
  }
};

struct Job {
  Reply (*run)(const Args &);
  Args args;
  uint32_t ip;                       // of whoever asked, who may be gone by then
  AsyncWebServerRequestPtr request;  // empties itself when the client has gone
};
static std::vector<Job> jobs;
static const size_t MAX_JOBS = 8, MAX_FIELDS = 1000;  // the second in characters for a whole request, or a few huge ones would use up the memory

static const uint16_t HISTORY = 1800;  // seconds
static Reading ring[HISTORY];
static uint16_t ringHead, ringCount;

void httpRecord() {
  ring[ringHead] = readingOf(*s, c->released);
  ringHead = (ringHead + 1) % HISTORY;
  if (ringCount < HISTORY) ringCount++;
}

// A website could point its own name at this board and so pass as the panel. Only our own addresses are answered.
static bool isOwn(AsyncWebServerRequest *r) {
  String h = r->host();
  int colon = h.indexOf(':');
  if (colon >= 0) h = h.substring(0, colon);
  h.toLowerCase();
  return h == "riden.local" || h == "riden" || h == r->client()->localIP().toString();
}
static bool ownHost(AsyncWebServerRequest *r) {
  if (isOwn(r)) return true;
  r->send(403, "text/plain", "open the panel by its address or riden.local");
  return false;
}

static const char *state() {
  static char b[1216];  // 1203 at most
  const uint16_t *r = s->regs;
  auto yes = [](bool x) { return x ? "true" : "false"; };
  snprintf_P(b, sizeof b,
             PSTR("{\"online\":%s,\"on\":%d,\"v\":" F100 ",\"i\":" F1000 ",\"p\":" F100 ",\"vset\":" F100 ",\"iset\":" F1000 ","
                  "\"ovp\":" F100 ",\"ocp\":" F1000 ",\"vin\":" F100 ",\"vmax\":%.2f,\"temp\":%d,\"ah\":" F1000 ",\"wh\":" F1000 ","
                  "\"cc\":%d,\"protect\":%d,\"lock\":%d,\"ton\":%lu,\"boot\":%d,\"buzz\":%d,\"light\":%d,"
                  "\"model\":%u,\"fw\":" F100 ",\"sn\":%u,\"ver\":\"%s\",\"ip\":\"%s\",\"rssi\":%d,\"uptime\":%lu,\"heap\":%u,\"erases\":%lu,\"reset\":\"%s\","
                  "\"auto\":[[%d,%.3f,%.3f],[%d,%.3f,%.3f],[%d,%.3f,%.3f]],\"seq\":[%d,%u,%.0f,%d,%d,%u],\"armed\":%s,\"released\":%s,\"stay\":%s,\"port\":%s,"
                  "\"setup\":\"%s\",\"setupPass\":\"%s\",\"tx\":%d,\"txFull\":%s,\"why\":%d,"
                  "\"log\":{\"on\":%s,\"id\":%lu,\"every\":%u,\"start\":%lu,\"rows\":%lu,\"room\":%lu,\"marks\":%u,\"end\":%d,\"waits\":%u},\"mqtt\":%d,\"addr\":%u,\"ev\":%lu}"),
             yes(s->online()), r[R_ON], X100(r[R_V]), X1000(r[R_I]), X100(s->reg32(R_P)), X100(r[R_VSET]), X1000(r[R_ISET]),
             X100(s->prot[0]), X1000(s->prot[1]), X100(r[R_VIN]), s->maxVolts(), r[R_TEMP_NEG] ? -r[R_TEMP] : r[R_TEMP],
             X1000(s->reg32(R_MAH)), X1000(s->reg32(R_MWH)),
             r[R_CC], r[R_PROTECT], r[R_LOCK], (unsigned long)c->secondsOn(), s->held(R_BOOT), s->held(R_BUZZ), s->held(R_LIGHT),
             r[R_ID], X100(r[R_FIRMWARE]), s->reg32(R_SERIAL), VERSION, address().c_str(), WiFi.isConnected() ? WiFi.RSSI() : 0,
             millis() / 1000, ESP.getFreeHeap(), (unsigned long)(flashErases() + logger->erases), ESP.getResetInfo().c_str(),
             c->saved.ruleOn[0], c->saved.ruleVal[0], c->progress[0], c->saved.ruleOn[1], c->saved.ruleVal[1], c->progress[1],
             c->saved.ruleOn[2], c->saved.ruleVal[2], c->progress[2], c->step, unsigned(c->seq.count), fmax(0, c->secondsLeft()), c->saved.stopOnCc, c->atEnd, c->seq.sum(),
             yes(c->armed), yes(c->released), yes(c->saved.stayConnected), yes(c->saved.scpiPort), setupName(), setupPass(), txPower(), yes(txFull()), c->why,
             yes(logger->running()), (unsigned long)logger->id, logger->every, (unsigned long)logger->startTime, (unsigned long)logger->rows,
             (unsigned long)logger->room(), logger->marks, logger->ended, logger->waits(), mqttStatus(), s->address, (unsigned long)c->events.changes);
  return b;
}
static Reply stateReply() { return {200, state(), "application/json"}; }

static Reply sendSequence(const Args &) {
  static const char *const KIND[] = {"HOLD", "RAMP", "OFF"};
  String out = "[";
  for (uint32_t k = 0; k < c->seq.count; k++) {
    char b[48];
    const Step &q = c->seq.step[k];
    snprintf_P(b, sizeof b, PSTR("%s[\"%s\"," F100 "," F1000 ",%.8g]"), k ? "," : "", KIND[q.kind], X100(q.v), X1000(q.i), q.ms / 1000.0);
    out += b;
  }
  return {200, out + "]", "application/json"};
}

// The supply's memories M1..M9.
static Reply sendPresets(const Args &) {
  if (c->released) return {409, F("the supply was disconnected, connect first")};
  uint16_t m[36];
  bool ok = false;
  for (int i = 0; i < 3 && !ok; i++) ok = s->read(R_MEMORY + 4, 36, m);
  if (!ok) return {502, F("RK6006 is not responding")};
  String out = "[";
  for (int k = 0; k < 36; k += 4) {
    char b[64];
    snprintf(b, sizeof b, "%s[" F100 "," F1000 "," F100 "," F1000 "]", k ? "," : "", X100(m[k]), X1000(m[k + 1]), X100(m[k + 2]), X1000(m[k + 3]));
    out += b;
  }
  return {200, out + "]", "application/json"};
}

// For the page itself. Another website can load the address too, but must not lock the supply's keypad by that.
static Reply wakePresets(const Args &a) {
  c->wake();
  return sendPresets(a);
}

// POST /scpi with cmd = one line of SCPI. 400: wrong, nothing was done. 502: the supply didn't do it.
static Reply handleScpi(const Args &a) {
  static Scpi scpi(*s, *c, storeSaved);
  std::string out = scpi.run(a.get("cmd").c_str());
  std::string errors = scpi.errors();
  // The reply holds copies of both.
  // cppcheck-suppress returnDanglingLifetime
  if (scpi.refused || scpi.failed) return {scpi.refused ? 400 : 502, errors.c_str()};
  // cppcheck-suppress returnDanglingLifetime
  return {200, out.c_str()};
}

// POST /api/port (allow SCPI over TCP) and /api/stay (stay connected to the supply while nobody uses the board) with on=0|1.
template <bool Saved::*FLAG> static Reply handleFlag(const Args &a) {
  c->saved.*FLAG = a.get("on") == "1";
  storeSaved(*c);
  return stateReply();
}

// POST /api/address with address: where the supply is. Taken only if it answers there, so nobody can lose it by a wrong number.
static Reply handleAddress(const Args &a) {
  String text = a.get("address");
  long at = text.toInt();
  if (text != String(at) || at < 1 || at > MAX_ADDRESS) return {400, F("the address must be 1 to 247")};
  if (!s->answers(at)) return {400, "no supply answers at address " + text};
  s->address = at;
  storeAddress(at);
  c->tick();
  return stateReply();
}

// POST /api/setup: open the network for choosing another Wi-Fi.
static Reply handleSetup(const Args &) {
  openSetup();
  return stateReply();
}

// POST /api/tx with dbm: how strongly the board transmits.
static Reply handleTx(const Args &a) {
  if (!setTxPower(a.get("dbm").toInt())) return {400, F("the power must be 8 to 20 dBm")};
  return stateReply();
}

// POST /api/setup-password with pass: for the board's own network.
static Reply handleSetupPass(const Args &a) {
  if (!setSetupPass(a.get("pass"))) return {400, F("the password needs 8 to 63 plain characters, without quotes or backslashes")};
  return stateReply();
}

// POST /api/update/start with size and crc of the file that follows to /api/update.
static Reply handleUpdate(const Args &a) {
  c->wake();
  String problem = updateStart(*s, *c, a.get("size").toInt(), strtoul(a.get("crc").c_str(), nullptr, 10));
  if (problem.length()) return {400, problem};
  logger->watch();  // the output has just gone off
  logger->stop(END_UPDATE);
  logger->finish();
  return {200, IMAGE};
}

// POST /api/log/start with every = seconds per row, time = seconds since 1970, output = 1: end when the output turns off, name.
// Or with sequence = 1: start and end with the sequence that waits or runs now.
static Reply startLog(const Args &a) {
  long every = a.get("every").toInt();
  uint32_t time = strtoul(a.get("time").c_str(), nullptr, 10);
  if (a.get("every") != String(every)) every = 0;
  if (!time) return {400, F("time is missing")};
  c->wake();  // or the first rows would have no reading
  if (every < 0) every = 0;
  const String name = a.get("name");
  const char *problem = a.get("sequence") == "1" ? logger->startWithSequence(every, time, name.c_str()) : logger->start(every, time, a.get("output") == "1", name.c_str());
  if (*problem) return {400, problem};
  return stateReply();
}

// POST /api/log/stop
static Reply stopLog(const Args &) {
  logger->stop(END_USER);
  return stateReply();
}

// POST /api/log/delete with id, 0 = all. The running log stays.
static Reply deleteLog(const Args &a) {
  uint32_t id = strtoul(a.get("id").c_str(), nullptr, 10);
  if (a.get("id") != String(id)) return {400, F("id is missing")};
  logger->remove(id);
  return stateReply();
}

// POST /api/log/mark: a numbered mark at this moment.
static Reply markLog(const Args &) {
  if (!logger->mark()) return {409, F("no log is running")};
  return stateReply();
}

// Without the password, only whether there is one. Nothing in the texts needs escaping, see mqttSet().
static Reply sendMqtt(const Args &) {
  const Mqtt &m = mqttSettings();
  char b[220];  // 189 at most
  snprintf_P(b, sizeof b, PSTR("{\"host\":\"%s\",\"port\":%u,\"user\":\"%s\",\"pass\":%s,\"prefix\":\"%s\"}"), m.host, m.port, m.user, *m.pass ? "true" : "false", m.prefix);
  return {200, b, "application/json"};
}

// POST /api/mqtt with host, port, user, prefix and pass. No host: off. Without pass the saved password stays.
static Reply handleMqtt(const Args &a) {
  const char *problem = mqttChange(a.get("host").c_str(), a.get("port").c_str(), a.get("user").c_str(), a.has("pass") ? a.get("pass").c_str() : nullptr, a.get("prefix").c_str());
  if (problem) return {400, FPSTR(problem)};
  return sendMqtt(a);
}

static void sendFresh(AsyncWebServerRequest *r, AsyncWebServerResponse *res) {
  res->addHeader("Cache-Control", "no-store");
  r->send(res);
}

// The first bytes of some sectors, one after the other. See log.h for what is in them.
static void sendSectors(AsyncWebServerRequest *r, uint32_t first, uint32_t count, uint32_t bytes) {
  auto *res = r->beginResponse("application/octet-stream", count * bytes, [=](uint8_t *out, size_t room, size_t at) {
    size_t done = 0;
    while (done < room && at + done < count * bytes) {
      uint32_t part[32], pos = (at + done) % bytes, skip = pos % 4;  // flash is read in words
      uint32_t n = std::min({uint32_t(sizeof part) - skip, bytes - pos, uint32_t(room - done)});
      logger->read(first + (at + done) / bytes, pos - skip, (uint8_t *)part, (skip + n + 3) & ~3u);
      memcpy(out + done, (uint8_t *)part + skip, n);
      done += n;
    }
    return done;
  });
  sendFresh(r, res);
}

// GET /api/log/data with sector and count.
static void sendLog(AsyncWebServerRequest *r) {
  long first = r->arg("sector").toInt(), count = r->arg("count").toInt();
  bool fits = r->hasArg("sector") && first >= 0 && count > 0 && count <= long(LOG_SECTORS) && first <= long(LOG_SECTORS) - count;
  if (!fits) return r->send(400, "text/plain", "there is no such sector");
  sendSectors(r, first, count, Log::SECTOR);
}

// Oldest to newest, one Reading a second, little-endian.
static void sendHistory(AsyncWebServerRequest *r) {
  size_t start = (ringCount < HISTORY ? 0 : ringHead) * 4, total = ringCount * 4;
  auto *res = r->beginResponse("application/octet-stream", total, [start, total](uint8_t *out, size_t room, size_t at) {
    size_t from = (start + at) % sizeof ring, n = std::min({room, total - at, sizeof ring - from});
    memcpy(out, (const uint8_t *)ring + from, n);
    return n;
  });
  sendFresh(r, res);
}

// GET /api/events: Events::Head, requests to the supply, the failed ones by kind, then the events from oldest to newest. Copied at once,
// because they can change while the answer is on its way.
static void sendEvents(AsyncWebServerRequest *r) {
  const Events &e = c->events;
  const Events::Head head = e.head();
  const uint32_t counts[] = {s->asked, s->failed[0], s->failed[1], s->failed[2], s->failed[3]};
  static_assert(Supply::FAILURES == 4, "the page reads this layout");
  auto all = std::make_shared<std::vector<uint8_t>>(sizeof head + sizeof counts + e.size() * sizeof(Event));
  uint8_t *to = all->data();
  memcpy(to, &head, sizeof head), to += sizeof head;
  memcpy(to, counts, sizeof counts), to += sizeof counts;
  for (uint32_t k = 0; k < e.size(); k++) memcpy(to, &e.at(k), sizeof(Event)), to += sizeof(Event);
  sendFresh(r, r->beginResponse("application/octet-stream", all->size(), [all](uint8_t *out, size_t room, size_t at) {
    size_t n = std::min(room, all->size() - at);
    memcpy(out, all->data() + at, n);
    return n;
  }));
}

static void sendPage(AsyncWebServerRequest *r) {
  bool same = r->header("If-None-Match") == PAGE_ETAG;
  auto *res = same ? r->beginResponse(304) : r->beginResponse(200, "text/html; charset=utf-8", PAGE, sizeof PAGE);
  if (!same) res->addHeader("Content-Encoding", "gzip");
  res->addHeader("ETag", PAGE_ETAG);
  res->addHeader("Cache-Control", "no-cache");
  r->send(res);
}

static void answer(AsyncWebServerRequest *r, int code, const char *type, const char *body) {
  sendFresh(r, r->beginResponse(code, type, body));
}

// Only the real command counts: any website can load our GET addresses with a cmd of its choice.
static bool isOff(Reply (*run)(const Args &), const Args &a) { return run == handleScpi && a.get("cmd").equalsIgnoreCase("OUTP OFF"); }

static void queue(AsyncWebServerRequest *r, Reply (*run)(const Args &)) {
  Args a;
  size_t size = 0;
  for (size_t k = 0; k < r->params(); k++) {
    auto *p = r->getParam(k);
    size += p->name().length() + p->value().length();
    if (k >= 8 || size > MAX_FIELDS) return r->send(413, "text/plain", "the request is too long");
    a.all.push_back({p->name(), p->value()});
  }
  if (isOff(run, a)) {  // off goes first, and nothing asked before it may still happen after it
    for (Job &job : jobs)
      if (auto waiting = job.request.lock()) waiting->send(503, "text/plain", "cancelled, the output was switched off");
    jobs.clear();
  }
  if (jobs.size() >= MAX_JOBS) return r->send(503, "text/plain", "too many requests at once");
  jobs.push_back({run, std::move(a), uint32_t(r->client()->remoteIP()), r->pause()});
}

template <Reply (*run)(const Args &)> static void get(AsyncWebServerRequest *r) {
  if (ownHost(r)) queue(r, run);
}

// Other websites can't add this header without permission, so they can't drive the supply through your browser.
template <Reply (*run)(const Args &)> static void post(AsyncWebServerRequest *r) {
  if (!ownHost(r)) return;
  if (r->header("X-Panel") != "1") return r->send(403, "text/plain", "missing X-Panel header");
  queue(r, run);
}

// Before anything else is done for a request. It holds its place until it is over, however it ends.
static void takePlace(AsyncWebServerRequest *r, ArMiddlewareNext next) {
  static const auto places = std::make_shared<char>(), longs = std::make_shared<char>();  // the copies are counted
  // A firmware file has already arrived when we get here. Phones ask for several addresses at once on the board's own network.
  if (viaSetup(r) || r->url() == "/api/update") return next();
  bool off = r->url() == "/scpi" && r->header("X-Panel") == "1" && r->arg("cmd").equalsIgnoreCase("OUTP OFF");
  Ask ask = off ? ASK_OFF : r->method() == HTTP_GET && r->url() != "/api/state" ? ASK_LONG : ASK_SHORT;
  if (!admitted(ask, longs.use_count() - 1, places.use_count() - 1, ESP.getFreeHeap())) {
    auto *res = r->beginResponse(429, "text/plain", "the board is busy, try again");
    res->addHeader("Refresh", "1");  // a browser that is opening the page tries again by itself
    return r->send(res);
  }
  r->onDisconnect([place = places, isLong = ask == ASK_LONG ? longs : nullptr] {});
  next();
}

void httpBegin(Supply &supply, Control &control, Log &log) {
  s = &supply;
  c = &control;
  logger = &log;
  web.addMiddleware(takePlace);
  networkRoutes(web);
  web.on("/", HTTP_GET, [](AsyncWebServerRequest *r) {
    if (viaSetup(r) && !isOwn(r)) return toSetup(r);  // a phone looking for the internet
    if (!ownHost(r)) return;
    // Macs take 5 s to look up a .local name without an IPv6 address, again and again. With the number nothing waits.
    if (r->host().startsWith("riden")) return r->redirect("http://" + r->client()->localIP().toString() + "/");
    sendPage(r);
  });
  web.on("/api/state", HTTP_GET, [](AsyncWebServerRequest *r) {
    if (!ownHost(r)) return;
    if (r->header("X-Panel") == "1") c->usedAt = stamp();  // an open page. Something that only reads along must not lock the keypad
    answer(r, 200, "application/json", state());
  });
  web.on("/api/history", HTTP_GET, [](AsyncWebServerRequest *r) { if (ownHost(r)) sendHistory(r); });
  web.on("/api/events", HTTP_GET, [](AsyncWebServerRequest *r) { if (ownHost(r)) sendEvents(r); });
  web.on("/api/presets", HTTP_GET, [](AsyncWebServerRequest *r) { if (ownHost(r)) queue(r, r->header("X-Panel") == "1" ? wakePresets : sendPresets); });
  web.on("/api/sequence", HTTP_GET, get<sendSequence>);
  // With the first two slots, where the name is.
  web.on("/api/log/index", HTTP_GET, [](AsyncWebServerRequest *r) { if (ownHost(r)) sendSectors(r, 0, LOG_SECTORS, sizeof(LogHead) + 2 * sizeof(LogSlot)); });
  web.on("/api/log/data", HTTP_GET, [](AsyncWebServerRequest *r) { if (ownHost(r)) sendLog(r); });
  web.on("/api/log/start", HTTP_POST, post<startLog>);
  web.on("/api/log/stop", HTTP_POST, post<stopLog>);
  web.on("/api/log/mark", HTTP_POST, post<markLog>);
  web.on("/api/log/delete", HTTP_POST, post<deleteLog>);
  web.on("/api/mqtt", HTTP_GET, get<sendMqtt>);
  web.on("/api/mqtt", HTTP_POST, post<handleMqtt>);
  web.on("/api/port", HTTP_POST, post<handleFlag<&Saved::scpiPort>>);
  web.on("/api/address", HTTP_POST, post<handleAddress>);
  web.on("/api/stay", HTTP_POST, post<handleFlag<&Saved::stayConnected>>);
  web.on("/scpi", HTTP_POST, post<handleScpi>);
  web.on("/api/tx", HTTP_POST, post<handleTx>);
  web.on("/api/setup-password", HTTP_POST, post<handleSetupPass>);
  web.on("/api/setup", HTTP_POST, post<handleSetup>);
  web.on("/api/update/start", HTTP_POST, post<handleUpdate>);
  updateRoutes(web, [](AsyncWebServerRequest *r) { return r->header("X-Panel") == "1"; });
  web.begin();
}

bool httpWaiting() { return !jobs.empty(); }

// One job per pass, so the safety rules get their turn in between.
void httpLoop() {
  if (jobs.empty()) return;
  Job job = std::move(jobs.front());
  jobs.erase(jobs.begin());
  if (job.request.expired() && !isOff(job.run, job.args)) return;  // whoever asked has gone, only switching off still matters
  c->events.by = {job.ip, BY_PANEL};
  Reply reply = job.run(job.args);
  c->events.by = Source();
  if (auto r = job.request.lock()) answer(r.get(), reply.code, reply.type, reply.body.c_str());
}
#endif
