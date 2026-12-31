#ifdef ARDUINO
#include "update.h"
#include <ESP8266WiFi.h>
#include <Updater.h>
#include <coredecls.h>
#include "storage.h"

const uint32_t SILENCE_MS = 15000;  // then the sender has gone

static size_t size, written;
static uint32_t wantCrc, crc, lastData, restartAt;
static bool active;

String updateStart(Supply &supply, Control &control, size_t bytes, uint32_t sum) {
  if (active || restartAt) return F("an update is already running");
  if (control.released) return F("the supply was disconnected, connect first");
  control.updating = true;  // nothing can switch it on from here
  control.off(UPDATING);
  for (int t = 0; t < 5 && supply.online() && supply.on(); t++) control.tick();
  if (supply.online() && supply.on()) {
    control.updating = false;
    return F("the output could not be switched off");
  }
  Update.runAsync(true);
  Update.clearError();
  if (!Update.begin(bytes)) {
    control.updating = false;
    return Update.getErrorString();
  }
  size = bytes, written = 0, wantCrc = sum, crc = 0xffffffff, lastData = millis(), active = true;
  return "";
}

static void stop() {
  if (active) Update.end();  // not finished, so this throws away what has arrived
  active = false;
}

void updateRoutes(AsyncWebServer &web, bool (*trusted)(AsyncWebServerRequest *)) {
  web.on("/api/update", HTTP_POST, [trusted](AsyncWebServerRequest *r) {
    if (!trusted(r)) return r->send(403, "text/plain", "not allowed");
    if (!active) return r->send(409, "text/plain", "the update was stopped");
    bool whole = written == size && crc == wantCrc;
    if (!whole) stop();
    if (!whole) return r->send(400, "text/plain", "the file arrived damaged, nothing was changed");
    active = false;
    if (!Update.end()) return r->send(400, "text/plain", Update.getErrorString());
    r->send(200, "text/plain", "ok");
    restartAt = millis() + 1500;
  }, nullptr, [trusted](AsyncWebServerRequest *r, uint8_t *data, size_t n, size_t at, size_t total) {
    if (!active || !trusted(r)) return;
    if (total != size || at != written || Update.write(data, n) != n) return stop();
    crc = crc32(data, n, crc);
    written += n;
    lastData = millis();
  });
}

void updateLoop(Control &control) {
  if (active && millis() - lastData > SILENCE_MS) stop();
  if (!active && !restartAt) control.updating = false;
  if (restartAt && int32_t(millis() - restartAt) >= 0) {
    storeNow();
    ESP.restart();
  }
}
#endif
