#ifdef ARDUINO
#include "storage.h"
#include <EEPROM.h>

const int WIFI_AT = 256;  // behind the settings, with room for them to grow
static_assert(sizeof(Saved) <= WIFI_AT, "the settings would overwrite the Wi-Fi network");

void loadSaved(Saved &out) {
  EEPROM.begin(WIFI_AT + sizeof(Wifi));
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
