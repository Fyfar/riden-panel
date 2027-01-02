#ifdef ARDUINO
#include "mqtt.h"
#ifdef ESP8266
#include <ESPAsyncTCP.h>
#else
#include <AsyncTCP.h>
#endif
#include "board.h"
#include "storage.h"

const uint32_t PAUSE_MS = 15000, ANSWER_MS = 10000, STUCK_MS = 300000;

// Of ESPAsyncTCP 2.0.0, from its code:
// - A connection attempt can't be called off. Deleting its client meanwhile would leave the network with a pointer to it.
// - After an error a client must not be used again. So each try gets its own.
// - If connecting fails after the name was looked up, nobody is told.
// Its callbacks run in between our code, so they only leave a note. All else happens in mqttLoop().
// AsyncTCP of the ESP32 has none of these limits, and there an attempt is simply dropped.
enum State : uint8_t { IDLE, CONNECTING, GREETING, READY, WAITING };
static State state;
static uint32_t since, lastSent;
static AsyncClient *tcp;
static volatile bool up, gone, late;
static uint8_t reply[4];  // the broker's first answer; nothing after it is looked at
static volatile uint8_t replied;

static Log *logger;
static Mqtt settings;
static bool changed;
static bool testing, logged;  // testing: only to see whether it works. logged: this connection was for a log
static uint32_t testAt;
static uint8_t tested;
static AsyncClient *aside;    // an attempt that is no longer wanted, until it is over
static volatile bool asideOver;
static uint32_t asideSince;
static uint8_t problem;  // the last try: 0, 3 or 4, as in mqttStatus()

static void go(State next) { state = next, since = millis(); }

static bool send(const uint8_t *data, size_t n) {  // all of it or nothing
  if (!n || gone || tcp->space() < n || tcp->add(reinterpret_cast<const char *>(data), n, ASYNC_WRITE_FLAG_COPY) != n) return false;
  lastSent = millis();
  return tcp->send();
}

static void sendSlot(const LogSlot &slot, uint32_t row) {
  if (state != READY || changed) return;
  uint8_t b[MESSAGE];
  send(b, slotPacket(b, sizeof b, settings.prefix, slot, *logger, row));
}

static void drop(State next, bool nicely = false) {
  if (nicely && !gone) {
    send(BYE, sizeof BYE);
#ifdef ESP8266
    tcp->close(true);
#else
    tcp->close();
#endif
  } else tcp->abort();  // gives back at once what was still to be sent
  delete tcp;
  tcp = nullptr;
  go(next);
}
static void fail(uint8_t why) {
  problem = why;
  drop(WAITING);
}

static void open() {
  up = gone = late = logged = false;
  testAt = millis();
  replied = 0;
  if (largestBlock() < 4096) return go(WAITING);  // running out of memory restarts the board, and that ends the output
  tcp = new AsyncClient;
  tcp->onConnect([](void *, AsyncClient *) { up = true; });
  tcp->onDisconnect([](void *, AsyncClient *) { gone = true; });  // also after an error
  tcp->onTimeout([](void *, AsyncClient *, uint32_t) { late = true; });  // 5 s without a sign that our data arrived
  tcp->onData([](void *, AsyncClient *, void *data, size_t n) {
    for (size_t k = 0; k < n && replied < sizeof reply; k++) reply[replied] = static_cast<uint8_t *>(data)[k], replied = replied + 1;
  });
  go(CONNECTING);
  if (!tcp->connect(settings.host, settings.port)) fail(3);
}

#ifdef ESP8266  // elsewhere this would change the callbacks while the other task may be using them
// Makes room for another attempt, after a corrected address for example. One at most: each takes memory.
static void putAside() {
  aside = tcp, asideSince = since, asideOver = false;
  aside->onConnect([](void *, AsyncClient *) { asideOver = true; });
  aside->onDisconnect([](void *, AsyncClient *) { asideOver = true; });
  tcp = nullptr;
  go(IDLE);
}
#endif

static void connecting(bool wanted) {
  if (gone) return fail(3);
  if (up) {
    if (!wanted) return drop(IDLE);
    char id[16];
    uint8_t b[MESSAGE];
    snprintf_P(id, sizeof id, PSTR("riden-%06x"), unsigned(chipId()));
    if (!send(b, connectPacket(b, sizeof b, settings, id))) return fail(3);
    return go(GREETING);
  }
#ifdef ESP8266
  if (!wanted && !aside) return putAside();
  if (millis() - since < STUCK_MS) return;
#else
  if (wanted && millis() - since < STUCK_MS) return;
#endif
  if (!wanted) return drop(IDLE);  // nothing refers to it any more after so long
  since = millis();
  if (!tcp->connect(settings.host, settings.port)) fail(3);
}

static void greeting(bool wanted) {
  if (!wanted) return drop(IDLE);
  if (replied == sizeof reply) {
    if (reply[0] != 0x20 || reply[1] != 2) return fail(3);  // not a broker
    if (reply[3]) return fail(4);
    problem = 0;
    return go(READY);
  }
  if (gone || late || millis() - since >= ANSWER_MS) fail(3);
}

static void ready(bool wanted) {
  if (gone || late) return fail(3);
  logged |= logger->running();
  if (!wanted) {
    if (logged && !logger->running() && !changed) {
      uint8_t b[MESSAGE];
      send(b, slotPacket(b, sizeof b, settings.prefix, logger->slotNow(E_END, logger->ended), *logger, 0));
    }
    return drop(IDLE, true);
  }
  if (millis() - lastSent >= KEEP_ALIVE * 500u) send(PING, sizeof PING);
}

// One try after a change, unless a log shows the same.
static void test() {
  if (logger->running()) testing = false;
  if (!testing || changed || state == IDLE) return;
  if (state == READY) tested = 2;
  else if (state == WAITING || millis() - testAt >= ANSWER_MS) tested = problem ? problem : 3;
  else return;
  testing = false;
}

void mqttLoop() {
  if (aside && (asideOver || millis() - asideSince >= STUCK_MS)) {
    aside->abort();
    delete aside;
    aside = nullptr;
  }
  test();
  if (state == IDLE || state == WAITING) {
    if (changed) state = IDLE, problem = 0;
    changed = false;
  }
  bool wanted = *settings.host && (logger->running() || testing) && !changed;
  if (state == CONNECTING) return connecting(wanted);
  if (state == GREETING) return greeting(wanted);
  if (state == READY) return ready(wanted);
  if (!wanted) state = IDLE, problem = 0;
  else if (state == WAITING && millis() - since < PAUSE_MS) return;
  else if (WiFi.isConnected()) open();
  else {
    problem = 3;
    if (testing) tested = 3, testing = false;
  }
}

void mqttBegin(Log &log) {
  logger = &log;
  loadMqtt(settings);
  log.onSlot = sendSlot;
}

const Mqtt &mqttSettings() { return settings; }

const char *mqttChange(const char *host, const char *port, const char *user, const char *pass, const char *prefix) {
  const char *why = mqttSet(settings, host, port, user, pass, prefix);
  if (why) return why;
  storeMqtt(settings);
  changed = true;
  tested = 0;
  testing = *settings.host && !logger->running();
  return nullptr;
}

int mqttStatus() {
  if (!*settings.host) return 0;
  if (!logger->running()) return testing ? 1 : tested;
  return state == READY ? 2 : problem ? problem : 1;
}
#endif
