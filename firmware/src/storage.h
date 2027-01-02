#pragma once
#include "board.h"
#include "control.h"
#include "message.h"
void loadSaved(Control &out);  // settings and steps; leaves the defaults when nothing valid is stored
void storeSaved(const Control &c);  // at most one write a minute, see saver.h
void storeLoop();                 // writes what waited long enough; call it all the time
void storeNow();                  // writes what waits; call it before a restart
uint32_t flashErases();           // since the start

struct Wifi {
  uint32_t magic = 0x57494631;
  char ssid[33] = "", pass[65] = "";
};
// Where the network was at the last start, so that the next one needn't search every channel.
struct Spot {
  uint32_t magic = 0x53504F54;
  uint8_t bssid[6] = {}, channel = 0, spare = 0;
};
// The password of the board's own network. The default is in the README, so owners should choose their own.
struct SetupPass {
  uint32_t magic = 0x41505731;
  char pass[64] = "ridenpanel";
};
struct TxPower {
  uint32_t magic = 0x54585031;
  uint32_t dbm = TX_DEFAULT;
};
void loadTxPower(TxPower &out);
void storeTxPower(const TxPower &t);
void loadSetupPass(SetupPass &out);
void storeSetupPass(const SetupPass &p);
const uint8_t MAX_ADDRESS = 247;  // of Modbus
uint8_t loadAddress();  // of the supply, 1 when none is stored
void storeAddress(uint8_t address);
void loadMqtt(Mqtt &out);  // leaves the defaults, which are off, when nothing valid is stored
void storeMqtt(const Mqtt &m);
bool loadWifi(Wifi &out);  // false when none is stored
void storeWifi(const Wifi &w);
bool loadSpot(Spot &out);  // false when none is stored
void storeSpot(const Spot &p);
