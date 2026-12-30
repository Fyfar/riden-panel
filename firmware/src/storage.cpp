#ifdef ARDUINO
#include "storage.h"
#include <EEPROM.h>

const int WIFI_AT = 256;  // behind the settings, with room for them to grow
const int PASS_AT = 384, TX_AT = 456;
static_assert(PASS_AT + sizeof(SetupPass) <= TX_AT, "the setup password would overwrite the power");
static_assert(WIFI_AT + sizeof(Wifi) <= PASS_AT, "the Wi-Fi network would overwrite the setup password");
static_assert(sizeof(Saved) <= WIFI_AT, "the settings would overwrite the Wi-Fi network");

void loadSaved(Saved &out) {
  EEPROM.begin(TX_AT + sizeof(TxPower));
  Saved s;
  uint32_t magic = s.magic;
  EEPROM.get(0, s);
  if (s.magic == 0x524B3031) s.magic = magic, s.scpiPort = false;  // saved before there was a port
  if (s.magic == magic && s.steps && s.steps <= MAX_STEPS) out = s;
}

void storeSaved(const Saved &s) {
  EEPROM.put(0, s);
  EEPROM.commit();
}

void loadTxPower(TxPower &out) {
  TxPower t;
  uint32_t magic = t.magic;
  EEPROM.get(TX_AT, t);
  if (t.magic == magic) out = t;
}

void storeTxPower(const TxPower &t) {
  EEPROM.put(TX_AT, t);
  EEPROM.commit();
}

void loadSetupPass(SetupPass &out) {
  SetupPass p;
  uint32_t magic = p.magic;
  EEPROM.get(PASS_AT, p);
  if (p.magic == magic && !p.pass[63] && strlen(p.pass) >= 8) out = p;
}

void storeSetupPass(const SetupPass &p) {
  EEPROM.put(PASS_AT, p);
  EEPROM.commit();
}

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
  EEPROM.put(WIFI_AT, s);
  EEPROM.commit();
}
#endif
