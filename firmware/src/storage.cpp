#ifdef ARDUINO
#include "storage.h"
#include <EEPROM.h>
#include "saver.h"

const int WIFI_AT = 256;  // behind the settings, with room for them to grow
const int PASS_AT = 384, TX_AT = 456, MQTT_AT = 464, ADDRESS_AT = 668, SPOT_AT = 676;
static_assert(PASS_AT + sizeof(SetupPass) <= TX_AT, "the setup password would overwrite the power");
static_assert(WIFI_AT + sizeof(Wifi) <= PASS_AT, "the Wi-Fi network would overwrite the setup password");
static_assert(sizeof(Saved) <= WIFI_AT, "the settings would overwrite the Wi-Fi network");

static_assert(TX_AT + sizeof(TxPower) <= MQTT_AT, "the power would overwrite the MQTT settings");
static_assert(MQTT_AT + sizeof(Mqtt) <= ADDRESS_AT, "the MQTT settings would overwrite the address");

struct Address {
  uint32_t magic = 0x41444431;
  uint32_t address = 1;
};
static_assert(ADDRESS_AT + sizeof(Address) <= SPOT_AT, "the address would overwrite the place of the network");

static uint32_t erases;
uint32_t flashErases() { return erases; }

// The only place that writes to flash, apart from an update. False when nothing has changed.
template <typename T> static bool put(int at, const T &x) {
  T old;
  EEPROM.get(at, old);
  if (!memcmp(&old, &x, sizeof x)) return false;
  EEPROM.put(at, x);
  if (!EEPROM.commit()) EEPROM.commit();  // once more, or it would be lost at the next restart
  erases++;
  return true;
}

void loadSaved(Saved &out) {
  EEPROM.begin(SPOT_AT + sizeof(Spot));
  Saved s;
  uint32_t magic = s.magic;
  EEPROM.get(0, s);
  if (s.magic == 0x524B3031) s.magic = 0x524B3032, s.scpiPort = false;  // saved before there was a port
  if (s.magic == 0x524B3032) s.magic = 0x524B3033, s.stopOnCc = false;  // saved before a sequence could stop on CC
  if (s.magic == 0x524B3033) s.magic = magic, s.stayConnected = false;  // saved when the board was always connected
  if (s.magic == magic && s.steps && s.steps <= MAX_STEPS) out = s;
}

static Saver saver([](const Saved &s) { return put(0, s); });
void storeSaved(const Saved &s) { saver.store(s); }
void storeLoop() { saver.tick(); }
void storeNow() { saver.flush(); }

void loadTxPower(TxPower &out) {
  TxPower t;
  uint32_t magic = t.magic;
  EEPROM.get(TX_AT, t);
  if (t.magic == magic) out = t;
}

void storeTxPower(const TxPower &t) { put(TX_AT, t); }

void loadSetupPass(SetupPass &out) {
  SetupPass p;
  uint32_t magic = p.magic;
  EEPROM.get(PASS_AT, p);
  if (p.magic == magic && !p.pass[63] && strlen(p.pass) >= 8) out = p;
}

void storeSetupPass(const SetupPass &p) { put(PASS_AT, p); }

uint8_t loadAddress() {
  Address a;
  uint32_t magic = a.magic;
  EEPROM.get(ADDRESS_AT, a);
  return a.magic == magic && a.address >= 1 && a.address <= MAX_ADDRESS ? a.address : 1;
}

void storeAddress(uint8_t address) {
  Address a;
  a.address = address;
  put(ADDRESS_AT, a);
}

void loadMqtt(Mqtt &out) {
  Mqtt m;
  uint32_t magic = m.magic;
  EEPROM.get(MQTT_AT, m);
  if (m.magic == magic && !m.host[63] && !m.user[32] && !m.pass[64] && !m.prefix[35]) out = m;
}

void storeMqtt(const Mqtt &m) { put(MQTT_AT, m); }

bool loadSpot(Spot &out) {
  Spot p;
  uint32_t magic = p.magic;
  EEPROM.get(SPOT_AT, p);
  if (p.magic != magic || p.channel < 1 || p.channel > 13) return false;
  out = p;
  return true;
}

void storeSpot(const Spot &p) { put(SPOT_AT, p); }

bool loadWifi(Wifi &out) {
  Wifi w;
  uint32_t magic = w.magic;
  EEPROM.get(WIFI_AT, w);
  if (w.magic != magic || w.ssid[32] || w.pass[64]) return false;
  out = w;
  return true;
}

void storeWifi(const Wifi &w) {
  Wifi s = w;
  s.magic = Wifi().magic;
  put(WIFI_AT, s);
}
#endif
