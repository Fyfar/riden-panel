#ifdef ARDUINO
#include "http.h"
#include <ESP8266WiFi.h>
#include <ESPAsyncWebServer.h>
#include <deque>
#include <vector>
#include "page.h"  // generated from web/ by tools/build_page.py
#include "storage.h"

// The server runs in the background and never waits for a slow client. Handlers only collect a request; everything that
// needs the supply is a job for the main loop, so nothing on the network can hold up the safety rules.
static AsyncWebServer web(80);
static Supply *s;
static Control *c;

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
  AsyncWebServerRequestPtr request;  // empties itself when the client has gone
};
static std::deque<Job> jobs;
static const size_t MAX_JOBS = 8;

static const uint16_t HISTORY = 1800;  // seconds
static uint16_t ring[HISTORY][2];      // volts x100, amps x1000; 0xFFFF = no reading
static uint16_t ringHead, ringCount;

void httpRecord() {
  ring[ringHead][0] = s->online() ? s->regs[R_V] : 0xFFFF;
  ring[ringHead][1] = s->online() ? s->regs[R_I] : 0xFFFF;
  ringHead = (ringHead + 1) % HISTORY;
  if (ringCount < HISTORY) ringCount++;
}

// A website could point its own name at this board and so pass as the panel. Only our own addresses are answered.
static bool ownHost(AsyncWebServerRequest *r) {
  String h = r->host();
  int colon = h.indexOf(':');
  if (colon >= 0) h = h.substring(0, colon);
  h.toLowerCase();
  if (h == "rk6006.local" || h == "rk6006" || h == WiFi.localIP().toString()) return true;
  r->send(403, "text/plain", "open the panel by its address or rk6006.local");
  return false;
}

static Reply stateReply() {
  static char b[1024];
  snprintf(b, sizeof b,
           "{\"online\":%s,\"on\":%d,\"v\":%.2f,\"i\":%.3f,\"p\":%.2f,\"vset\":%.2f,\"iset\":%.3f,"
           "\"ovp\":%.2f,\"ocp\":%.3f,\"vin\":%.2f,\"vmax\":%.2f,\"temp\":%d,\"ah\":%.3f,\"wh\":%.3f,"
           "\"cc\":%d,\"protect\":%d,\"lock\":%d,\"ton\":%lu,\"boot\":%d,\"buzz\":%d,\"light\":%d,"
           "\"model\":%u,\"fw\":%.2f,\"sn\":%u,\"ver\":\"%s\",\"ip\":\"%s\",\"rssi\":%d,\"uptime\":%lu,\"heap\":%u,\"reset\":\"%s\","
           "\"auto\":[[%d,%.3f,%.3f],[%d,%.3f,%.3f],[%d,%.3f,%.3f]],\"seq\":[%d,%d,%.0f],\"armed\":%s,\"released\":%s,\"why\":%d}",
           s->online() ? "true" : "false", s->regs[18], s->regs[10] / 100.0, s->regs[11] / 1000.0, s->reg32(12) / 100.0,
           s->regs[8] / 100.0, s->regs[9] / 1000.0, s->prot[0] / 100.0, s->prot[1] / 1000.0, s->regs[14] / 100.0, s->maxVolts(),
           s->regs[4] ? -s->regs[5] : s->regs[5], s->reg32(38) / 1000.0, s->reg32(40) / 1000.0, s->regs[17], s->regs[16], s->regs[15],
           (unsigned long)c->secondsOn(), s->opts[1], s->opts[2], s->opts[5], s->regs[0], s->regs[3] / 100.0, s->reg32(1),
           VERSION, WiFi.localIP().toString().c_str(), WiFi.RSSI(), millis() / 1000, ESP.getFreeHeap(), ESP.getResetReason().c_str(),
           c->saved.ruleOn[0], c->saved.ruleVal[0], c->progress[0], c->saved.ruleOn[1], c->saved.ruleVal[1], c->progress[1],
           c->saved.ruleOn[2], c->saved.ruleVal[2], c->progress[2], c->step, c->saved.steps,
           fmax(0, c->secondsLeft()), c->armed ? "true" : "false", c->released ? "true" : "false", c->why);
  return {200, b, "application/json"};
}

// Switching off must work even while the keypad has the supply.
static bool takeBack() {
  if (!c->released) return false;
  c->release(false);
  c->tick();
  return s->online();
}

// Fills in why a change can't be made now.
static bool ready(const Args &a, Reply &no) {
  if (c->released && a.get("on") != "0") no = {409, "the keypad is unlocked, lock it first"};
  else if (!takeBack() && !s->online()) {
    if (a.get("on") == "0") c->off(NONE);  // remembered until the supply answers
    no = {503, "RK6006 is not responding"};
  } else return true;
  return false;
}

static bool number(const String &s, double max, double &x) {
  char *end;
  x = strtod(s.c_str(), &end);
  return end != s.c_str() && !*end && x >= 0 && x <= max + 1e-6;
}

// A command we can't accept is a sign that something is wrong, so a live output goes off.
static Reply refuse(String message) {
  if (s->on()) {
    c->off(REFUSED);
    message += ", so the output was switched off";
  }
  return {400, message};
}

static Reply unconfirmed() { return {502, "RK6006 did not take the change, so the output is switched off"}; }

// POST /api/set with any of the names in FIELD. Everything is checked before anything is written.
static Reply handleSet(const Args &a) {
  Reply no;
  if (!ready(a, no)) return no;
  int32_t want[FIELDS];
  bool any = false;
  for (int k = 0; k < FIELDS; k++) {
    want[k] = -1;
    if (!a.has(FIELD[k].name)) continue;
    double x;
    if (!number(a.get(FIELD[k].name), c->maxOf(k), x))
      return refuse(String(FIELD[k].name) + " must be between 0 and " + String(c->maxOf(k), 2));
    want[k] = lround(x * FIELD[k].scale);
    any = true;
  }
  if (!any) return refuse("nothing to set");
  return c->change(want) ? stateReply() : unconfirmed();
}

// POST /api/auto with rule=0..2, on=0|1 and value (minutes, Ah or amps).
static Reply handleAuto(const Args &a) {
  Reply no;
  if (!ready(a, no)) return no;
  const double max[RULES] = {10000, 1000, MAX_AMPS};
  double rule, on, value;
  if (!number(a.get("rule"), RULES - 1, rule) || !number(a.get("on"), 1, on) ||
      !number(a.get("value"), max[int(rule)], value) || value < 0.001)
    return refuse("value out of range");
  c->setRule(Rule(int(rule)), on, value);
  storeSaved(c->saved);
  return stateReply();
}

static Reply sendSequence(const Args &) {
  String out = "[";
  for (int k = 0; k < c->saved.steps; k++) {
    char b[48];
    snprintf(b, sizeof b, "%s[%.2f,%.3f,%.0f]", k ? "," : "", c->saved.step[k].v, c->saved.step[k].i, c->saved.step[k].secs);
    out += b;
  }
  return {200, out + "]", "application/json"};
}

// POST /api/sequence with run=0 to stop (the output stays as it is), or run=1, loop=0|1, steps=v,i,s;v,i,s...
// run=1 with the output off only approves it: it starts when the output is switched on.
static Reply handleSequence(const Args &a) {
  Reply no;
  if (!ready(a, no)) return no;
  if (a.get("run") != "1") {
    c->stopSequence();
    return stateReply();
  }
  Saved old = c->saved;
  Saved &n = c->saved;
  n.steps = 0;
  String rest = a.get("steps");
  while (rest.length()) {
    int end = rest.indexOf(';');
    String one = end < 0 ? rest : rest.substring(0, end);
    rest = end < 0 ? "" : rest.substring(end + 1);
    int p = one.indexOf(','), q = one.indexOf(',', p + 1);
    double v, i, secs;
    if (n.steps == MAX_STEPS || p < 0 || q < 0 || !number(one.substring(0, p), 60, v) ||
        !number(one.substring(p + 1, q), MAX_AMPS, i) || !number(one.substring(q + 1), 86400, secs)) {
      String message = "step " + String(n.steps + 1) + " is out of range";
      c->saved = old;
      return refuse(message);
    }
    n.step[n.steps++] = {float(v), float(i), float(secs)};
  }
  int bad = n.steps ? c->badStep() : 0;
  if (bad >= 0) {
    c->saved = old;
    return refuse("step " + String(bad + 1) + " is missing, out of range or would trip the over-voltage cutoff");
  }
  storeSaved(n);
  return c->runSequence(a.get("loop") == "1") ? stateReply() : unconfirmed();
}

// POST /api/keypad with free=1 to unlock the supply's keypad by going silent, free=0 to take over again.
static Reply handleKeypad(const Args &a) {
  bool on = a.get("free") == "1";
  if (!c->released && !s->online()) return {503, "RK6006 is not responding"};
  if (!c->release(on)) return {409, "auto-off or a sequence is active and can't work while the keypad is unlocked"};
  c->tick();
  return stateReply();
}

// The supply's memories M1..M9.
static Reply sendPresets(const Args &) {
  if (c->released) return {409, "the keypad is unlocked, lock it first"};
  uint16_t m[36];
  bool ok = false;
  for (int i = 0; i < 3 && !ok; i++) ok = s->read(R_MEMORY + 4, 36, m);
  if (!ok) return {502, "RK6006 is not responding"};
  String out = "[";
  for (int k = 0; k < 36; k += 4) {
    char b[64];
    snprintf(b, sizeof b, "%s[%.2f,%.3f,%.2f,%.3f]", k ? "," : "", m[k] / 100.0, m[k + 1] / 1000.0, m[k + 2] / 100.0, m[k + 3] / 1000.0);
    out += b;
  }
  return {200, out + "]", "application/json"};
}

// POST /api/presets with slot=1..9 stores the settings now in use.
static Reply savePreset(const Args &a) {
  Reply no;
  if (!ready(a, no)) return no;
  double n;
  if (!number(a.get("slot"), 9, n) || n < 1 || n != int(n)) return refuse("slot must be 1 to 9");
  uint16_t v[4] = {s->regs[R_VSET], s->regs[R_ISET], s->prot[0], s->prot[1]};
  for (int k = 0; k < 4; k++)
    if (!s->write(R_MEMORY + 4 * int(n) + k, v[k])) {
      c->off(UNCONFIRMED);
      return unconfirmed();
    }
  return sendPresets(a);
}

// Oldest to newest, one pair a second: volts x100 and amps x1000 as little-endian uint16.
static void sendHistory(AsyncWebServerRequest *r) {
  size_t start = (ringCount < HISTORY ? 0 : ringHead) * 4, total = ringCount * 4;
  auto *res = r->beginResponse("application/octet-stream", total, [start, total](uint8_t *out, size_t room, size_t at) {
    size_t from = (start + at) % sizeof ring, n = std::min({room, total - at, sizeof ring - from});
    memcpy(out, (const uint8_t *)ring + from, n);
    return n;
  });
  res->addHeader("Cache-Control", "no-store");
  r->send(res);
}

static void sendPage(AsyncWebServerRequest *r) {
  bool same = r->header("If-None-Match") == PAGE_ETAG;
  auto *res = same ? r->beginResponse(304) : r->beginResponse(200, "text/html; charset=utf-8", PAGE, sizeof PAGE);
  if (!same) res->addHeader("Content-Encoding", "gzip");
  res->addHeader("ETag", PAGE_ETAG);
  res->addHeader("Cache-Control", "no-cache");
  r->send(res);
}

static void answer(AsyncWebServerRequest *r, const Reply &reply) {
  auto *res = r->beginResponse(reply.code, reply.type, reply.body);
  res->addHeader("Cache-Control", "no-store");
  r->send(res);
}

static void queue(AsyncWebServerRequest *r, Reply (*run)(const Args &)) {
  Args a;
  for (size_t k = 0; k < r->params(); k++) a.all.push_back({r->getParam(k)->name(), r->getParam(k)->value()});
  if (a.get("on") == "0" && run == handleSet) {  // off goes first, and nothing asked before it may still happen after it
    for (Job &job : jobs)
      if (auto waiting = job.request.lock()) waiting->send(503, "text/plain", "cancelled, the output was switched off");
    jobs.clear();
  }
  if (jobs.size() >= MAX_JOBS) return r->send(503, "text/plain", "too many requests at once");
  jobs.push_back({run, a, r->pause()});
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

void httpBegin(Supply &supply, Control &control) {
  s = &supply;
  c = &control;
  web.on("/", HTTP_GET, [](AsyncWebServerRequest *r) { if (ownHost(r)) sendPage(r); });
  web.on("/api/state", HTTP_GET, [](AsyncWebServerRequest *r) { if (ownHost(r)) answer(r, stateReply()); });
  web.on("/api/history", HTTP_GET, [](AsyncWebServerRequest *r) { if (ownHost(r)) sendHistory(r); });
  web.on("/api/set", HTTP_POST, post<handleSet>);
  web.on("/api/presets", HTTP_GET, get<sendPresets>);
  web.on("/api/presets", HTTP_POST, post<savePreset>);
  web.on("/api/keypad", HTTP_POST, post<handleKeypad>);
  web.on("/api/auto", HTTP_POST, post<handleAuto>);
  web.on("/api/sequence", HTTP_GET, get<sendSequence>);
  web.on("/api/sequence", HTTP_POST, post<handleSequence>);
  web.begin();
}

// One job per pass, so the safety rules get their turn in between.
void httpLoop() {
  if (jobs.empty()) return;
  Job job = std::move(jobs.front());
  jobs.pop_front();
  if (job.request.expired() && job.args.get("on") == "1") return;  // whoever wanted the output on has gone
  Reply reply = job.run(job.args);
  if (auto r = job.request.lock()) answer(r.get(), reply);
}
#endif
