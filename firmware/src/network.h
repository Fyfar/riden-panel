// Joins your Wi-Fi. When it can't, it opens its own network for a while, again and again, until it is back. Without a known
// Wi-Fi its own network stays open. The panel works there too, and /setup chooses another Wi-Fi. The known one is replaced
// only after the new one has been joined.
#pragma once
#include <ESPAsyncWebServer.h>
void networkBegin();
void networkLoop();
bool wifiJoined();                        // your Wi-Fi, not the board's own network
void networkRoutes(AsyncWebServer &web);
void openSetup();                         // for ten minutes, or until a new network has been joined
const char *setupName();                  // the name of the board's own network while it is open, else ""
const char *setupPass();
bool setSetupPass(const String &pass);    // false if it can't be used
bool setTxPower(int dbm);                 // 8 to 20, false if it is something else
int txPower();
bool txFull();                            // full power instead, because the Wi-Fi was lost since the start
String address();                         // where the panel is found
bool viaSetup(AsyncWebServerRequest *r);  // the request came in over the board's own network
void toSetup(AsyncWebServerRequest *r);   // sends the browser to the setup page
