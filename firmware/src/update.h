// Installs a firmware file sent by the panel. The output goes off first and stays off until the restart.
#pragma once
#include <ESPAsyncWebServer.h>
#include "control.h"
String updateStart(Supply &supply, Control &control, size_t size, uint32_t crc);  // "" or what is wrong
void updateRoutes(AsyncWebServer &web, bool (*trusted)(AsyncWebServerRequest *));
void updateLoop(Control &control);
