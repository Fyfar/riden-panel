// Joins your Wi-Fi. Without one it opens its own, open network with a page to choose yours. Nothing else is served there:
// anyone nearby can join it, so the supply must stay out of reach.
#pragma once
#include <ESPAsyncWebServer.h>
void networkBegin();
void networkLoop();
void networkRoutes(AsyncWebServer &web);
void sendSetupPage(AsyncWebServerRequest *r);
void openSetup();                         // for ten minutes, or until a network has been joined
const char *setupName();                  // the name of the setup network while it is open, else ""
bool fromSetup(const IPAddress &local, const IPAddress &remote);  // the connection came in over the setup network
inline bool viaSetup(AsyncWebServerRequest *r) { return fromSetup(r->client()->localIP(), r->client()->remoteIP()); }
