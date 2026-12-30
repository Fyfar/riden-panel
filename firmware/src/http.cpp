#ifdef ARDUINO
#include "http.h"
#include <ESP8266WebServer.h>
#include <ESP8266WiFi.h>
#include "page.h"  // generated from web/ by tools/build_page.py
#include "storage.h"

static ESP8266WebServer web(80);
static Supply *s;
static Control *c;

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
static bool ownHost() {
  String h = web.hostHeader();
  int colon = h.indexOf(':');
  if (colon >= 0) h = h.substring(0, colon);
  h.toLowerCase();
  if (h == "rk6006.local" || h == "rk6006" || h == WiFi.localIP().toString()) return true;
  web.send(403, "text/plain", "open the panel by its address or rk6006.local");
  return false;
}

static void sendState() {
  static char b[1024];
  snprintf(b, sizeof b,
           "{\"online\":%s,\"on\":%d,\"v\":%.2f,\"i\":%.3f,\"p\":%.2f,\"vset\":%.2f,\"iset\":%.3f,"
           "\"ovp\":%.2f,\"ocp\":%.3f,\"vin\":%.2f,\"vmax\":%.2f,\"temp\":%d,\"ah\":%.3f,\"wh\":%.3f,"
           "\"cc\":%d,\"protect\":%d,\"lock\":%d,\"ton\":%lu,\"boot\":%d,\"buzz\":%d,\"light\":%d,"
           "\"model\":%u,\"fw\":%.2f,\"sn\":%u,\"ver\":\"%s\",\"ip\":\"%s\",\"rssi\":%d,\"uptime\":%lu,\"reset\":\"%s\","
           "\"auto\":[[%d,%.3f,%.3f],[%d,%.3f,%.3f],[%d,%.3f,%.3f]],\"seq\":[%d,%d,%.0f],\"armed\":%s,\"released\":%s,\"why\":%d}",
           s->online() ? "true" : "false", s->regs[18], s->regs[10] / 100.0, s->regs[11] / 1000.0, s->reg32(12) / 100.0,
           s->regs[8] / 100.0, s->regs[9] / 1000.0, s->prot[0] / 100.0, s->prot[1] / 1000.0, s->regs[14] / 100.0, s->maxVolts(),
           s->regs[4] ? -s->regs[5] : s->regs[5], s->reg32(38) / 1000.0, s->reg32(40) / 1000.0, s->regs[17], s->regs[16], s->regs[15],
           (unsigned long)c->secondsOn(), s->opts[1], s->opts[2], s->opts[5], s->regs[0], s->regs[3] / 100.0, s->reg32(1),
           VERSION, WiFi.localIP().toString().c_str(), WiFi.RSSI(), millis() / 1000, ESP.getResetReason().c_str(),
           c->saved.ruleOn[0], c->saved.ruleVal[0], c->progress[0], c->saved.ruleOn[1], c->saved.ruleVal[1], c->progress[1],
           c->saved.ruleOn[2], c->saved.ruleVal[2], c->progress[2], c->step, c->saved.steps,
           fmax(0, c->secondsLeft()), c->armed ? "true" : "false", c->released ? "true" : "false", c->why);
  web.sendHeader("Cache-Control", "no-store");
  web.send(200, "application/json", b);
}

// Other websites can't add this header without permission, so they can't drive the supply through your browser.
// Switching off must work even while the keypad has the supply.
static bool takeBack() {
  if (!c->released) return false;
  c->release(false);
  c->tick();
  return s->online();
}

static bool allowed() {
  if (!ownHost()) return false;
  if (web.header("X-Panel") != "1") web.send(403, "text/plain", "missing X-Panel header");
  else if (c->released && web.arg("on") != "0") web.send(409, "text/plain", "the keypad is unlocked, lock it first");
  else if (!takeBack() && !s->online()) {
    if (web.arg("on") == "0") c->off(NONE);  // remembered until the supply answers
    web.send(503, "text/plain", "RK6006 is not responding");
  }
  else return true;
  return false;
}

static bool number(const String &s, double max, double &x) {
  char *end;
  x = strtod(s.c_str(), &end);
  return end != s.c_str() && !*end && x >= 0 && x <= max + 1e-6;
}

// A command we can't accept is a sign that something is wrong, so a live output goes off.
static void refuse(String message) {
  if (s->on()) {
    c->off(REFUSED);
    message += ", so the output was switched off";
  }
  web.send(400, "text/plain", message);
}

static void unconfirmed() { web.send(502, "text/plain", "RK6006 did not confirm the change, so the output was switched off"); }

// POST /api/set with any of the names in FIELD. Everything is checked before anything is written.
static void handleSet() {
  if (!allowed()) return;
  int32_t want[FIELDS];
  bool any = false;
  for (int k = 0; k < FIELDS; k++) {
    want[k] = -1;
    if (!web.hasArg(FIELD[k].name)) continue;
    double x;
    if (!number(web.arg(FIELD[k].name), c->maxOf(k), x))
      return refuse(String(FIELD[k].name) + " must be between 0 and " + String(c->maxOf(k), 2));
    want[k] = lround(x * FIELD[k].scale);
    any = true;
  }
  if (!any) return refuse("nothing to set");
  c->change(want) ? sendState() : unconfirmed();
}

// POST /api/auto with rule=0..2, on=0|1 and value (minutes, Ah or amps).
static void handleAuto() {
  if (!allowed()) return;
  const double max[RULES] = {10000, 1000, MAX_AMPS};
  double rule, on, value;
  if (!number(web.arg("rule"), RULES - 1, rule) || !number(web.arg("on"), 1, on) ||
      !number(web.arg("value"), max[int(rule)], value) || value < 0.001)
    return refuse("value out of range");
  c->setRule(Rule(int(rule)), on, value);
  storeSaved(c->saved);
  sendState();
}

static void sendSequence() {
  String out = "[";
  for (int k = 0; k < c->saved.steps; k++) {
    char b[48];
    snprintf(b, sizeof b, "%s[%.2f,%.3f,%.0f]", k ? "," : "", c->saved.step[k].v, c->saved.step[k].i, c->saved.step[k].secs);
    out += b;
  }
  web.sendHeader("Cache-Control", "no-store");
  web.send(200, "application/json", out + "]");
}

// POST /api/sequence with run=0 to stop (the output stays as it is), or run=1, loop=0|1, steps=v,i,s;v,i,s...
// run=1 with the output off only approves it: it starts when the output is switched on.
static void handleSequence() {
  if (!allowed()) return;
  if (web.arg("run") != "1") {
    c->stopSequence();
    return sendState();
  }
  Saved old = c->saved;
  Saved &n = c->saved;
  n.steps = 0;
  String rest = web.arg("steps");
  while (rest.length()) {
    int end = rest.indexOf(';');
    String one = end < 0 ? rest : rest.substring(0, end);
    rest = end < 0 ? "" : rest.substring(end + 1);
    int a = one.indexOf(','), b = one.indexOf(',', a + 1);
    double v, i, secs;
    if (n.steps == MAX_STEPS || a < 0 || b < 0 || !number(one.substring(0, a), 60, v) ||
        !number(one.substring(a + 1, b), MAX_AMPS, i) || !number(one.substring(b + 1), 86400, secs)) {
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
  c->runSequence(web.arg("loop") == "1") ? sendState() : unconfirmed();
}

// POST /api/keypad with free=1 to unlock the supply's keypad by going silent, free=0 to take over again.
static void handleKeypad() {
  bool on = web.arg("free") == "1";
  if (!c->released && !allowed()) return;
  if (c->released) {
    if (!ownHost()) return;
    if (web.header("X-Panel") != "1") return web.send(403, "text/plain", "missing X-Panel header");
  }
  if (!c->release(on)) return web.send(409, "text/plain", "auto-off or a sequence is active and can't work while the keypad is unlocked");
  c->tick();
  sendState();
}

// The supply's memories M1..M9.
static void sendPresets() {
  if (c->released) return web.send(409, "text/plain", "the keypad is unlocked, lock it first");
  uint16_t m[36];
  bool ok = false;
  for (int i = 0; i < 3 && !ok; i++) ok = s->read(R_MEMORY + 4, 36, m);
  if (!ok) return web.send(502, "text/plain", "RK6006 is not responding");
  String out = "[";
  for (int k = 0; k < 36; k += 4) {
    char b[64];
    snprintf(b, sizeof b, "%s[%.2f,%.3f,%.2f,%.3f]", k ? "," : "", m[k] / 100.0, m[k + 1] / 1000.0, m[k + 2] / 100.0, m[k + 3] / 1000.0);
    out += b;
  }
  web.sendHeader("Cache-Control", "no-store");
  web.send(200, "application/json", out + "]");
}

// POST /api/presets with slot=1..9 stores the settings now in use.
static void savePreset() {
  if (!allowed()) return;
  double n;
  if (!number(web.arg("slot"), 9, n) || n < 1 || n != int(n)) return refuse("slot must be 1 to 9");
  uint16_t v[4] = {s->regs[R_VSET], s->regs[R_ISET], s->prot[0], s->prot[1]};
  for (int k = 0; k < 4; k++)
    if (!s->write(R_MEMORY + 4 * int(n) + k, v[k])) {
      c->off(UNCONFIRMED);
      return unconfirmed();
    }
  sendPresets();
}

// Oldest to newest, one pair a second: volts x100 and amps x1000 as little-endian uint16.
static void sendHistory() {
  uint16_t start = ringCount < HISTORY ? 0 : ringHead, first = min<uint16_t>(ringCount, HISTORY - start);
  web.sendHeader("Cache-Control", "no-store");
  web.setContentLength(ringCount * 4);
  web.send(200, "application/octet-stream", "");
  if (first) web.sendContent((const char *)ring[start], first * 4);
  if (ringCount > first) web.sendContent((const char *)ring[0], (ringCount - first) * 4);
}

static void sendPage() {
  web.sendHeader("ETag", PAGE_ETAG);
  web.sendHeader("Cache-Control", "no-cache");
  if (web.header("If-None-Match") == PAGE_ETAG) return web.send(304);
  web.sendHeader("Content-Encoding", "gzip");
  web.send_P(200, "text/html; charset=utf-8", (PGM_P)PAGE, sizeof PAGE);
}

void httpBegin(Supply &supply, Control &control) {
  s = &supply;
  c = &control;
  web.collectHeaders("X-Panel", "If-None-Match");
  web.on("/", HTTP_GET, [] { if (ownHost()) sendPage(); });
  web.on("/api/state", HTTP_GET, [] { if (ownHost()) sendState(); });
  web.on("/api/set", HTTP_POST, handleSet);
  web.on("/api/presets", HTTP_GET, [] { if (ownHost()) sendPresets(); });
  web.on("/api/presets", HTTP_POST, savePreset);
  web.on("/api/keypad", HTTP_POST, handleKeypad);
  web.on("/api/auto", HTTP_POST, handleAuto);
  web.on("/api/sequence", HTTP_GET, [] { if (ownHost()) sendSequence(); });
  web.on("/api/sequence", HTTP_POST, handleSequence);
  web.on("/api/history", HTTP_GET, [] { if (ownHost()) sendHistory(); });
  web.begin();
}

void httpLoop() { web.handleClient(); }
#endif
