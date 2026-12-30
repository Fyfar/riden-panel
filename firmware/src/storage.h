#pragma once
#include "control.h"
void loadSaved(Saved &out);  // leaves the defaults when nothing valid is stored
void storeSaved(const Saved &s);

struct Wifi {
  uint32_t magic = 0x57494631;
  char ssid[33] = "", pass[65] = "";
};
// The password of the board's own network. The default is in the README, so owners should choose their own.
struct SetupPass {
  uint32_t magic = 0x41505731;
  char pass[64] = "ridenpanel";
};
struct TxPower {
  uint32_t magic = 0x54585031;
  uint32_t dbm = 20;
};
void loadTxPower(TxPower &out);
void storeTxPower(const TxPower &t);
void loadSetupPass(SetupPass &out);
void storeSetupPass(const SetupPass &p);
bool loadWifi(Wifi &out);  // false when none is stored
void storeWifi(const Wifi &w);
