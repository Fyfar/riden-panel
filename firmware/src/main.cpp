// Riden Panel. See control.h for the rules about the output.
#ifdef ARDUINO
#include <ArduinoOTA.h>
#include <ESP8266mDNS.h>
#include "board.h"
#include "http.h"
#include "log.h"
#include "mqtt.h"
#include "network.h"
#include "port.h"
#include "secrets_or_none.h"
#include "storage.h"
#include "update.h"

#define PANEL_VERSION "0.3.0"
const char VERSION[] = PANEL_VERSION;
const char IMAGE[] = "riden-panel:esp8266:" PANEL_VERSION ":";  // the panel looks for this before it installs a file

const bool OTA = sizeof OTA_PASS > 1;
static_assert(!OTA || sizeof OTA_PASS > 8, "OTA_PASS in secrets.h needs at least 8 characters");

Supply supply;
Control control(supply);
Log logger(supply, control);

void setup() {
  lineBegin();
  loadSaved(control.saved);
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
    ArduinoOTA.begin();
  } else MDNS.begin("riden");
  httpBegin(supply, control, logger);
}

void loop() {
  static uint32_t lastPoll, lastRecord;
  if (OTA) ArduinoOTA.handle();
  else MDNS.update();
  networkLoop();
  updateLoop(control);
  httpLoop();
  portLoop(supply, control);
  storeLoop();
  if (millis() - lastPoll >= 400) {
    lastPoll = millis();
    control.attend(logger.running() || control.updating);
    control.tick();
    logger.watch();
    logger.save(httpWaiting() || control.offPending());  // here, because the next reading is furthest away
  }
  mqttLoop();
  if (millis() - lastRecord >= 1000) {
    lastRecord += 1000;
    httpRecord();
  }
  delay(1);  // time for the Wi-Fi; without it a page takes three times as long
}
#endif
