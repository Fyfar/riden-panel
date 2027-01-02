// Riden Panel. See control.h for the rules about the output.
#ifdef ARDUINO
#include <ArduinoOTA.h>
#include "board.h"
#include "http.h"
#include "log.h"
#include "mqtt.h"
#include "network.h"
#include "port.h"
#include "secrets_or_none.h"
#include "storage.h"
#include "install.h"

#define PANEL_VERSION "0.6.0"
const char VERSION[] = PANEL_VERSION;
const char IMAGE[] = "riden-panel:" CHIP ":" PANEL_VERSION ":";  // the panel looks for this before it installs a file

const bool OTA = sizeof OTA_PASS > 1;
static_assert(!OTA || sizeof OTA_PASS > 8, "OTA_PASS in secrets.h needs at least 8 characters");

Supply supply;
Control control(supply);
Log logger(supply, control);

void setup() {
  boardBegin();
  lineBegin();
  const Start start = startReason();
  control.events.boot = randomNumber();
  control.events.add(Source{start.address, NOBODY}, EV_START, start.reason, start.cause);
  loadSaved(control);
  supply.address = loadAddress();
  logger.begin();
  mqttBegin(logger);
  networkBegin();
  if (OTA) {
    ArduinoOTA.setHostname("riden");  // also registers riden.local
    ArduinoOTA.setPassword(OTA_PASS);
    ArduinoOTA.onStart([] {
      control.off(UPDATING);
      logger.stop(END_UPDATE);
      logger.finish();
      storeNow();
    });
#ifndef ESP8266
    ArduinoOTA.onProgress([](unsigned, unsigned) { giveWay(); });  // it receives the whole file in one go
#endif
    ArduinoOTA.begin();
  } else MDNS.begin("riden");
  httpBegin(supply, control, logger);
  boardReady();
}

static void noteWifi() {
  static bool was;
  if (wifiJoined() == was) return;
  was = !was;
  control.events.add(Source(), was ? EV_WIFI : EV_WIFI_LOST);
}

void loop() {
  static uint32_t lastPoll, lastRecord;
  if (OTA) ArduinoOTA.handle();
#ifdef ESP8266
  else MDNS.update();
#endif
  networkLoop();
  noteWifi();
  updateLoop(control);
  httpLoop();
  portLoop(supply, control);
  storeLoop();
  if (millis() - lastPoll >= 400) {
    lastPoll = millis();
    control.attend(logger.running() || control.updating);
    control.tick();
    control.notice();
    logger.watch();
    logger.save(httpWaiting() || control.offPending());  // here, because the next reading is furthest away
  }
  mqttLoop();
  if (millis() - lastRecord >= 1000) {
    lastRecord += 1000;
    httpRecord();
  }
  giveWay();
}
#endif
