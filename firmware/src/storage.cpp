#ifdef ARDUINO
#include "storage.h"
#include <EEPROM.h>

void loadSaved(Saved &out) {
  EEPROM.begin(sizeof(Saved));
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
#endif
