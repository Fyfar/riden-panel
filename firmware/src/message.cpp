#include "message.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "decimals.h"

static bool plain(const char *s, const char *also) {
  for (; *s; s++)
    if (!(*s >= 'a' && *s <= 'z') && !(*s >= 'A' && *s <= 'Z') && !(*s >= '0' && *s <= '9') && !strchr(also, *s)) return false;
  return true;
}
static bool printable(const char *s) {  // quotes and backslashes would need care in the JSON
  for (; *s; s++)
    if (*s < ' ' || *s > '~' || *s == '"' || *s == '\\') return false;
  return true;
}

const char *mqttSet(Mqtt &m, const char *host, const char *port, const char *user, const char *pass, const char *prefix) {
  Mqtt fresh;
  if (!*host) return m = fresh, nullptr;
  size_t slash = strlen(prefix);
  long number = strlen(port) <= 5 && strspn(port, "0123456789") == strlen(port) ? atol(port) : 0;
  if (strlen(host) >= sizeof fresh.host || !plain(host, ".-")) return PSTR("the broker must be an IP address or a name, 63 characters at most");
  if (number < 1 || number > 65535) return PSTR("the port must be 1 to 65535");
  if (strlen(user) >= sizeof fresh.user || !printable(user)) return PSTR("the user can have 32 plain characters, without quotes or backslashes");
  if (pass && (strlen(pass) >= sizeof fresh.pass || !printable(pass))) return PSTR("the password can have 64 plain characters, without quotes or backslashes");
  if (pass && *pass && !*user) return PSTR("a password needs a user");
  if (!slash || slash >= sizeof fresh.prefix || !plain(prefix, "_-/") || prefix[0] == '/' || prefix[slash - 1] == '/')
    return PSTR("the topic must be 1 to 35 letters, digits, _, - or /, without / at its ends");
  // Or anyone could have the saved password sent to a broker of their own.
  if (!pass && *user && *m.pass && (strcmp(host, m.host) || number != m.port)) return PSTR("another broker needs the password again");
  if (!pass) pass = *user ? m.pass : "";
  fresh.port = number;
  strcpy(fresh.host, host), strcpy(fresh.user, user), strcpy(fresh.pass, pass), strcpy(fresh.prefix, prefix);
  m = fresh;
  return nullptr;
}

// Collects a packet behind room for its longest head.
namespace {
struct Packet {
  static const size_t HEAD = 3;
  uint8_t *out;
  size_t size, n = HEAD;
  bool fits = true;
  Packet(uint8_t *to, size_t room) : out(to), size(room) {}
  void add(const void *data, size_t len) {
    if (!(fits = fits && n + len <= size)) return;
    memcpy(out + n, data, len);
    n += len;
  }
  void byte(uint8_t b) { add(&b, 1); }
  void word(uint16_t w) { byte(w >> 8), byte(w); }
  void text(const char *s) { word(strlen(s)), add(s, strlen(s)); }
  void print(const char *format, ...) __attribute__((format(printf, 2, 3))) {  // format: in flash
    if (!fits) return;
    va_list args;
    va_start(args, format);
    int len = vsnprintf_P(reinterpret_cast<char *>(out) + n, size - n, format, args);
    va_end(args);
    if ((fits = len >= 0 && size_t(len) < size - n)) n += len;
  }
  size_t finish(uint8_t type) {
    size_t len = n - HEAD;
    if (!fits || len > 16383) return 0;
    size_t head = len > 127 ? 3 : 2;
    memmove(out + head, out + HEAD, len);
    out[0] = type;
    out[1] = len > 127 ? (len & 127) | 128 : len;
    if (len > 127) out[2] = len >> 7;
    return head + len;
  }
};
}  // namespace

size_t connectPacket(uint8_t *out, size_t size, const Mqtt &m, const char *id) {
  if (size < Packet::HEAD) return 0;
  Packet p(out, size);
  p.text("MQTT");
  p.byte(4);  // version 3.1.1
  p.byte(2 | (*m.user ? 0x80 : 0) | (*m.pass ? 0x40 : 0));  // 2: the broker remembers nothing from before
  p.word(KEEP_ALIVE);
  p.text(id);
  if (*m.user) p.text(m.user);
  if (*m.pass) p.text(m.pass);
  return p.finish(0x10);
}

// Names in flash, all of the same size.
typedef char Name[12];
static const Name EVENTS[] PROGMEM = {"", "on", "off", "trip", "set", "step", "silent", "keypad", "back", "mark", "dropped", "end", "cc", "cv"};
static const Name WHY[] PROGMEM = {"", "time", "charge", "current", "finished", "restarted", "link", "unconfirmed", "update", "cc"};
static const Name ENDS[] PROGMEM = {"", "user", "output", "full", "update", "flash", "sequence"};
static const Name TRIPS[] PROGMEM = {"", "ovp", "ocp", "other"};
static_assert(sizeof EVENTS / sizeof *EVENTS == E_CV + 1 && sizeof WHY / sizeof *WHY == SEQUENCE_CC + 1 && sizeof ENDS / sizeof *ENDS == END_SEQUENCE + 1, "a name is missing");

template <size_t N> static const char *name(Name &out, const Name (&names)[N], unsigned k) {
  memcpy_P(out, names[k < N ? k : N - 1], sizeof out);
  return out;
}

static void event(Packet &p, const LogSlot &slot) {
  Name b;
  unsigned type = slot.kind & 0x7F, value = slot.event.value;
  p.print(PSTR(",\"event\":\"%s\""), name(b, EVENTS, type));
  if (type == E_OFF) name(b, WHY, value);
  else if (type == E_END) name(b, ENDS, value);
  else if (type == E_TRIP) name(b, TRIPS, value);
  else *b = 0;
  if (*b) p.print(PSTR(",\"why\":\"%s\""), b);
  if (type == E_STEP || type == E_MARK || type == E_DROPPED) p.print(PSTR(",\"n\":%u"), value);
  p.print(PSTR(",\"vset\":" F100 ",\"iset\":" F1000 ",\"v\":" F100 ",\"i\":" F1000 "}"),
          X100(slot.event.vset), X1000(slot.event.iset), X100(slot.event.v), X1000(slot.event.i));
}

static void reading(Packet &p, const LogSlot &slot, unsigned unit) {
  auto &r = slot.row;
  const char *mode = slot.kind & L_KEYPAD ? "keypad" : slot.kind & L_NONE ? "none" : !(slot.kind & L_ON) ? "off" : slot.kind & L_CC ? "CC" : "CV";
  p.print(PSTR(",\"mode\":\"%s\""), mode);
  if (!(slot.kind & L_NONE))
    p.print(PSTR(",\"v\":" F100 ",\"vmin\":" F100 ",\"vmax\":" F100 ",\"i\":" F1000 ",\"imin\":" F1000 ",\"imax\":" F1000 ",\"iavg\":" F1000 ",\"pavg\":" F100),
            X100(r.v), X100(r.vmin), X100(r.vmax), X1000(r.i * unit), X1000(r.imin * unit), X1000(r.imax * unit), X1000(r.iavg * unit), X100(r.pavg * unit));
  p.byte('}');
}

size_t slotPacket(uint8_t *out, size_t size, const char *prefix, const LogSlot &slot, const Log &log, uint32_t row) {
  if (size < Packet::HEAD) return 0;
  bool isEvent = slot.kind & 0x80;
  const char *leaf = isEvent ? "/event" : "/log";
  Packet p(out, size);
  p.word(strlen(prefix) + strlen(leaf));
  p.add(prefix, strlen(prefix)), p.add(leaf, strlen(leaf));
  unsigned long after = isEvent ? slot.event.at : (row + 1) * log.every;  // a row has the time of its end
  p.print(PSTR("{\"log\":%lu"), (unsigned long)log.id);
  if (!isEvent) p.print(PSTR(",\"row\":%lu"), (unsigned long)row);
  p.print(PSTR(",\"time\":%lu"), log.startTime + after);
  if (isEvent) event(p, slot);
  else reading(p, slot, log.unit);
  return p.finish(0x30);  // sent once, not kept by the broker
}
