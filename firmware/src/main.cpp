// RK6006 web panel on an ESP8266. Page and JSON API on port 80, OTA updates.
// Wires: D4 -> module Rx, D7 <- module Tx, GND. (RK6006 Bluetooth connector, 115200 8N1.)
// Hardware UARTs on purpose: SoftwareSerial at 115200 lost most replies.
#include <Arduino.h>
#include <ArduinoOTA.h>
#include <EEPROM.h>
#include <ESP8266WebServer.h>
#include <ESP8266WiFi.h>
#include "page.h"  // generated from web/ by build_page.py
#include "secrets.h"  // WIFI_SSID, WIFI_PASS, OTA_PASS

const char VERSION[] = "0.1.0";

ESP8266WebServer web(80);
uint16_t regs[42];  // registers 0..41
uint16_t prot[2];   // registers 82..83: OVP, OCP
uint16_t opts[6];   // registers 67..72: take-out, output on at power-up, buzzer, logo, language, backlight
bool haveSlow;      // prot and opts have been read at least once
uint32_t lastOk;    // millis() of the last good read, 0 = never
uint32_t onSince;   // millis() when the output was seen turning on
uint32_t ahAtOn;    // the supply's charge counter (mAh) at that moment

// Auto-off rules and the sequence run here, so they work with every browser closed. Kept in flash.
enum { BY_TIME, BY_CHARGE, BY_CURRENT, RULES };  // minutes, Ah, amps
const uint8_t MAX_STEPS = 10;
const uint32_t LOW_CURRENT_MS = 10000;  // how long the current must stay low
struct Saved {
  uint32_t magic;
  bool ruleOn[RULES];
  float ruleVal[RULES];
  uint8_t steps;
  struct { float v, i, secs; } step[MAX_STEPS];
} saved = {0x524B3031, {false, false, false}, {60, 2, 0.1}, 3, {{5, 1, 10}, {9, 1, 10}, {12, 1, 10}}};
float progress[RULES];  // 0..1
uint32_t lowSince;
int8_t seqStep = -1;  // -1 = not running
bool seqLoop;
uint32_t stepAt;
uint8_t offReason;  // 1..3 = auto-off rule, 4 = sequence finished, 0 = anything else

const uint16_t HISTORY = 1800;  // seconds
uint16_t ring[HISTORY][2];      // volts x100, amps x1000; 0xFFFF = no reading
uint16_t ringHead, ringCount;

uint16_t crc16(const uint8_t *p, size_t n) {
  uint16_t c = 0xFFFF;
  while (n--) {
    c ^= *p++;
    for (int i = 0; i < 8; i++) c = c & 1 ? (c >> 1) ^ 0xA001 : c >> 1;
  }
  return c;
}

// Sends one Modbus request and waits for its reply.
// ponytail: blocks ~150 ms per call, fine for a few browsers; make it async if the page feels slow.
bool modbus(uint8_t fn, uint16_t addr, uint16_t val, uint8_t *reply, size_t len) {
  uint8_t req[8] = {1, fn, uint8_t(addr >> 8), uint8_t(addr), uint8_t(val >> 8), uint8_t(val)};
  uint16_t c = crc16(req, 6);
  req[6] = c;
  req[7] = c >> 8;
  while (Serial.available()) Serial.read();
  Serial1.write(req, 8);
  if (Serial.readBytes(reply, len) != len) return false;
  return reply[0] == 1 && reply[1] == fn && crc16(reply, len - 2) == (reply[len - 2] | reply[len - 1] << 8);
}

bool readRegs(uint16_t addr, uint16_t n, uint16_t *out) {
  uint8_t r[5 + 2 * 42];
  if (!modbus(3, addr, n, r, 5 + 2 * n) || r[2] != 2 * n) return false;
  for (int i = 0; i < n; i++) out[i] = r[3 + 2 * i] << 8 | r[4 + 2 * i];
  return true;
}

// The reply to a write echoes the request. Safe to retry: writing the same value twice is harmless.
bool writeReg(uint16_t addr, uint16_t val) {
  uint8_t r[8];
  for (int i = 0; i < 3; i++)
    if (modbus(6, addr, val, r, 8) && (r[2] << 8 | r[3]) == addr && (r[4] << 8 | r[5]) == val) return true;
  return false;
}

uint32_t reg32(int i) { return uint32_t(regs[i]) << 16 | regs[i + 1]; }
bool online() { return lastOk && millis() - lastOk < 3000; }

// Settings change rarely, so they are read every 10th time or when asked.
void poll(bool all = false) {
  static uint8_t n;
  bool wasOn = regs[18];
  if (!readRegs(0, 42, regs)) return;
  if (regs[18] && !wasOn) {
    onSince = millis();
    ahAtOn = reg32(38);
    lowSince = offReason = 0;
  }
  if (all || !haveSlow || ++n >= 10) {
    n = 0;
    if (readRegs(82, 2, prot) && readRegs(67, 6, opts)) haveSlow = true;
  }
  if (haveSlow) lastOk = millis();
}

void record() {
  ring[ringHead][0] = online() ? regs[10] : 0xFFFF;
  ring[ringHead][1] = online() ? regs[11] : 0xFFFF;
  ringHead = (ringHead + 1) % HISTORY;
  if (ringCount < HISTORY) ringCount++;
}

// Highest reachable output for the present input voltage (formula from dzwer/RK6006-Python-Module).
double maxVolts() { return constrain(regs[14] / 100.0 / 1.1 - 1.5, 0.0, 60.0); }

// Lowers the current limit before touching the voltage, and raises it after.
bool applyStep(int n) {
  uint16_t v = lround(saved.step[n].v * 100), i = lround(saved.step[n].i * 1000);
  return i < regs[9] ? writeReg(9, i) && writeReg(8, v) : writeReg(8, v) && writeReg(9, i);
}

void turnOff(uint8_t reason) {
  if (!writeReg(18, 0)) return;  // still on, so the next pass tries again
  regs[18] = 0;
  offReason = reason;
  seqStep = -1;
}

// Runs after every poll.
void automation() {
  if (!online()) return;
  for (float &p : progress) p = 0;
  if (!regs[18]) {
    if (millis() - stepAt > 2000) seqStep = -1;  // switched off or tripped; the grace covers a sequence just starting
    return;
  }
  uint32_t mah = reg32(38);
  if (mah < ahAtOn) ahAtOn = 0;  // the supply restarted its counter
  if (regs[11] >= saved.ruleVal[BY_CURRENT] * 1000) lowSince = 0;
  else if (!lowSince) lowSince = millis() | 1;
  const float now[RULES] = {(millis() - onSince) / 60000.0f / saved.ruleVal[BY_TIME],
                            (mah - ahAtOn) / 1000.0f / saved.ruleVal[BY_CHARGE],
                            lowSince ? float(millis() - lowSince) / LOW_CURRENT_MS : 0};
  for (int k = 0; k < RULES; k++) {
    if (!saved.ruleOn[k]) continue;
    progress[k] = min(now[k], 1.0f);
    if (now[k] >= 1) return turnOff(k + 1);
  }
  if (seqStep < 0 || millis() - stepAt < saved.step[seqStep].secs * 1000) return;
  int next = seqStep + 1;
  if (next >= saved.steps) {
    if (!seqLoop) return turnOff(4);
    next = 0;
  }
  if (applyStep(next)) {  // otherwise the next pass tries again
    seqStep = next;
    stepAt = millis();
  }
}

void sendState() {
  static char b[1024];
  snprintf(b, sizeof b,
           "{\"online\":%s,\"on\":%d,\"v\":%.2f,\"i\":%.3f,\"p\":%.2f,\"vset\":%.2f,\"iset\":%.3f,"
           "\"ovp\":%.2f,\"ocp\":%.3f,\"vin\":%.2f,\"vmax\":%.2f,\"temp\":%d,\"ah\":%.3f,\"wh\":%.3f,"
           "\"cc\":%d,\"protect\":%d,\"lock\":%d,\"ton\":%lu,\"boot\":%d,\"buzz\":%d,\"light\":%d,"
           "\"model\":%u,\"fw\":%.2f,\"sn\":%u,\"ver\":\"%s\",\"ip\":\"%s\",\"rssi\":%d,\"uptime\":%lu,\"reset\":\"%s\","
           "\"auto\":[[%d,%.3f,%.3f],[%d,%.3f,%.3f],[%d,%.3f,%.3f]],\"seq\":[%d,%d,%.0f],\"why\":%d}",
           online() ? "true" : "false", regs[18], regs[10] / 100.0, regs[11] / 1000.0, reg32(12) / 100.0,
           regs[8] / 100.0, regs[9] / 1000.0, prot[0] / 100.0, prot[1] / 1000.0, regs[14] / 100.0, maxVolts(),
           regs[4] ? -regs[5] : regs[5], reg32(38) / 1000.0, reg32(40) / 1000.0, regs[17], regs[16], regs[15],
           regs[18] ? (millis() - onSince) / 1000 : 0UL, opts[1], opts[2], opts[5], regs[0], regs[3] / 100.0, reg32(1),
           VERSION, WiFi.localIP().toString().c_str(), WiFi.RSSI(), millis() / 1000, ESP.getResetReason().c_str(),
           saved.ruleOn[0], saved.ruleVal[0], progress[0], saved.ruleOn[1], saved.ruleVal[1], progress[1],
           saved.ruleOn[2], saved.ruleVal[2], progress[2], seqStep, saved.steps,
           seqStep < 0 ? 0.0 : max(0.0, saved.step[seqStep].secs - (millis() - stepAt) / 1000.0), offReason);
  web.sendHeader("Cache-Control", "no-store");
  web.send(200, "application/json", b);
}

// Other websites can't add this header without permission, so they can't drive the supply through your browser.
bool allowed() {
  if (web.header("X-Panel") != "1") web.send(403, "text/plain", "missing X-Panel header");
  else if (!online()) web.send(503, "text/plain", "RK6006 is not responding");
  else return true;
  return false;
}

bool number(const String &s, double max, double &x) {
  char *end;
  x = strtod(s.c_str(), &end);
  return end != s.c_str() && !*end && x >= 0 && x <= max + 1e-6;
}

enum { VSET, ISET, OVP, OCP, ON, BOOT, BUZZ, LIGHT, FIELDS };

// POST /api/set with any of the names below. Everything is checked before anything is written.
void handleSet() {
  if (!allowed()) return;
  const struct { const char *name; uint16_t reg; double max; int scale; } f[FIELDS] = {
      {"vset", 8, maxVolts(), 100}, {"iset", 9, 6.1, 1000}, {"ovp", 82, 62.0, 100}, {"ocp", 83, 6.2, 1000},
      {"on", 18, 1, 1}, {"boot", 68, 1, 1}, {"buzz", 69, 1, 1}, {"light", 72, 5, 1}};
  int32_t want[FIELDS];
  bool any = false;
  for (int k = 0; k < FIELDS; k++) {
    want[k] = -1;
    if (!web.hasArg(f[k].name)) continue;
    double x;
    if (!number(web.arg(f[k].name), f[k].max, x))
      return web.send(400, "text/plain", String(f[k].name) + " must be between 0 and " + String(f[k].max, 2));
    want[k] = lround(x * f[k].scale);
    any = true;
  }
  if (!any) return web.send(400, "text/plain", "nothing to set");
  if (want[VSET] >= 0 || want[ISET] >= 0) seqStep = -1;  // a manual change takes over from the sequence

  auto put = [&](int k) { return want[k] < 0 || writeReg(f[k].reg, want[k]); };
  // A cutoff moves before its setpoint when rising and after it when falling, so a live output doesn't trip midway.
  auto pair = [&](int set, int cut, uint16_t oldCut) {
    return want[cut] > oldCut ? put(cut) && put(set) : put(set) && put(cut);
  };
  auto volts = [&] { return pair(VSET, OVP, prot[0]); };
  auto amps = [&] { return pair(ISET, OCP, prot[1]); };
  // Turning off goes first, turning on last; a lower current limit goes before a voltage change.
  bool ok = want[ON] != 0 || put(ON);
  ok = ok && (want[ISET] >= 0 && want[ISET] < regs[9] ? amps() && volts() : volts() && amps());
  ok = ok && put(BOOT) && put(BUZZ) && put(LIGHT) && (want[ON] != 1 || put(ON));
  poll(true);
  if (!ok) return web.send(502, "text/plain", "RK6006 did not confirm the change");
  sendState();
}

void save() {
  EEPROM.put(0, saved);
  EEPROM.commit();
}

// POST /api/auto with rule=0..2, on=0|1 and value (minutes, Ah or amps).
void handleAuto() {
  if (!allowed()) return;
  const double max[RULES] = {10000, 1000, 6.1};
  double rule, on, value;
  if (!number(web.arg("rule"), RULES - 1, rule) || !number(web.arg("on"), 1, on) ||
      !number(web.arg("value"), max[int(rule)], value) || value < 0.001)
    return web.send(400, "text/plain", "value out of range");
  int k = rule;
  saved.ruleOn[k] = on;
  saved.ruleVal[k] = value;
  if (k == BY_CURRENT) lowSince = 0;
  save();
  sendState();
}

void sendSequence() {
  String out = "[";
  for (int k = 0; k < saved.steps; k++) {
    char b[48];
    snprintf(b, sizeof b, "%s[%.2f,%.3f,%.0f]", k ? "," : "", saved.step[k].v, saved.step[k].i, saved.step[k].secs);
    out += b;
  }
  web.sendHeader("Cache-Control", "no-store");
  web.send(200, "application/json", out + "]");
}

// POST /api/sequence with run=0 to stop (the output stays as it is), or run=1, loop=0|1, steps=v,i,s;v,i,s...
void handleSequence() {
  if (!allowed()) return;
  if (web.arg("run") != "1") {
    seqStep = -1;
    return sendState();
  }
  Saved s = saved;
  s.steps = 0;
  String rest = web.arg("steps");
  while (rest.length()) {
    int end = rest.indexOf(';');
    String one = end < 0 ? rest : rest.substring(0, end);
    rest = end < 0 ? "" : rest.substring(end + 1);
    int a = one.indexOf(','), b = one.indexOf(',', a + 1);
    double v, i, secs;
    if (s.steps == MAX_STEPS || a < 0 || b < 0 || !number(one.substring(0, a), maxVolts(), v) ||
        !number(one.substring(a + 1, b), 6.1, i) || !number(one.substring(b + 1), 86400, secs) || secs < 1)
      return web.send(400, "text/plain", "step " + String(s.steps + 1) + " is out of range");
    if (lround(v * 100) >= prot[0])
      return web.send(400, "text/plain", "step " + String(s.steps + 1) + " would trip the over-voltage cutoff");
    s.step[s.steps++] = {float(v), float(i), float(secs)};
  }
  if (!s.steps) return web.send(400, "text/plain", "no steps");
  saved = s;
  save();
  seqLoop = web.arg("loop") == "1";
  if (!applyStep(0) || (!regs[18] && !writeReg(18, 1))) return web.send(502, "text/plain", "RK6006 did not confirm the change");
  seqStep = 0;
  stepAt = millis();
  poll(true);
  sendState();
}

// The supply's memories M1..M9: registers 84..119, four each.
void sendPresets() {
  uint16_t m[36];
  bool ok = false;
  for (int i = 0; i < 3 && !ok; i++) ok = readRegs(84, 36, m);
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
void savePreset() {
  if (!allowed()) return;
  int n = web.arg("slot").toInt();
  if (n < 1 || n > 9) return web.send(400, "text/plain", "slot must be 1 to 9");
  uint16_t v[4] = {regs[8], regs[9], prot[0], prot[1]};
  for (int k = 0; k < 4; k++)
    if (!writeReg(80 + 4 * n + k, v[k])) return web.send(502, "text/plain", "RK6006 did not confirm the change");
  sendPresets();
}

// Oldest to newest, one pair a second: volts x100 and amps x1000 as little-endian uint16.
void sendHistory() {
  uint16_t start = ringCount < HISTORY ? 0 : ringHead, first = min<uint16_t>(ringCount, HISTORY - start);
  web.sendHeader("Cache-Control", "no-store");
  web.setContentLength(ringCount * 4);
  web.send(200, "application/octet-stream", "");
  if (first) web.sendContent((const char *)ring[start], first * 4);
  if (ringCount > first) web.sendContent((const char *)ring[0], (ringCount - first) * 4);
}

void sendPage() {
  web.sendHeader("ETag", PAGE_ETAG);
  web.sendHeader("Cache-Control", "no-cache");
  if (web.header("If-None-Match") == PAGE_ETAG) return web.send(304);
  web.sendHeader("Content-Encoding", "gzip");
  web.send_P(200, "text/html; charset=utf-8", (PGM_P)PAGE, sizeof PAGE);
}

void setup() {
  Serial.setRxBufferSize(256);
  Serial.begin(115200);
  Serial.setTimeout(300);
  Serial.swap();          // UART0 RX -> D7 (its TX moves to D8, unused)
  Serial1.begin(115200);  // TX only, on D4

  EEPROM.begin(sizeof(Saved));
  Saved s;
  EEPROM.get(0, s);
  if (s.magic == saved.magic && s.steps <= MAX_STEPS) saved = s;

  WiFi.mode(WIFI_STA);
  WiFi.setSleepMode(WIFI_NONE_SLEEP);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  ArduinoOTA.setHostname("rk6006");  // also registers rk6006.local
  ArduinoOTA.setPassword(OTA_PASS);
  ArduinoOTA.begin();

  web.collectHeaders("X-Panel", "If-None-Match");
  web.on("/", HTTP_GET, sendPage);
  web.on("/api/state", HTTP_GET, sendState);
  web.on("/api/set", HTTP_POST, handleSet);
  web.on("/api/presets", HTTP_GET, sendPresets);
  web.on("/api/presets", HTTP_POST, savePreset);
  web.on("/api/auto", HTTP_POST, handleAuto);
  web.on("/api/sequence", HTTP_GET, sendSequence);
  web.on("/api/sequence", HTTP_POST, handleSequence);
  web.on("/api/history", HTTP_GET, sendHistory);
  web.begin();
}

void loop() {
  ArduinoOTA.handle();
  web.handleClient();
  static uint32_t lastPoll, lastRecord;
  if (millis() - lastPoll >= 400) {
    lastPoll = millis();
    poll();
    automation();
  }
  if (millis() - lastRecord >= 1000) {
    lastRecord += 1000;
    record();
  }
}
