#pragma once
#include "control.h"
void loadSaved(Saved &out);  // leaves the defaults when nothing valid is stored
void storeSaved(const Saved &s);

struct Wifi {
  uint32_t magic = 0x57494631;
  char ssid[33] = "", pass[65] = "";
};
bool loadWifi(Wifi &out);  // false when none is stored
void storeWifi(const Wifi &w);
