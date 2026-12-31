#pragma once
#include "message.h"

// Sends the running log to a broker, if one is saved. Nothing here waits, and what can't be sent at once is dropped.
void mqttBegin(Log &log);
void mqttLoop();
const Mqtt &mqttSettings();
const char *mqttChange(const char *host, const char *port, const char *user, const char *pass, const char *prefix);  // see mqttSet()
int mqttStatus();  // 0 off, 1 connecting, 2 connected, 3 not reachable, 4 refused. Without a log: of the try after the last change, 0 = none
