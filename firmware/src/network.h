// Joins your Wi-Fi. When it can't, it opens its own network for a while with a page to choose another, again and again.
// The known Wi-Fi is replaced only after the new one has been joined. That network has the password of the known Wi-Fi;
// it is open only when there is none, and then nobody can control the supply.
#pragma once
#include <ESPAsyncWebServer.h>
void networkBegin();
void networkLoop();
void networkRoutes(AsyncWebServer &web);
void sendSetupPage(AsyncWebServerRequest *r);
void openSetup();                         // for ten minutes, or until a new network has been joined
bool setupUnguarded();                    // the setup network is open to anyone
const char *setupName();                  // the name of the setup network while it is open, else ""
bool fromSetup(const IPAddress &local, const IPAddress &remote);  // the connection came in over the setup network
inline bool viaSetup(AsyncWebServerRequest *r) { return fromSetup(r->client()->localIP(), r->client()->remoteIP()); }
