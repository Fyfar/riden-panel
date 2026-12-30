// RK6006 web panel. See control.h for the rules about the output.
#ifdef ARDUINO
#include <ArduinoOTA.h>
#include <ESP8266WiFi.h>
#include "board.h"
#include "http.h"
#include "port.h"
#include "secrets.h"  // WIFI_SSID, WIFI_PASS, OTA_PASS
#include "storage.h"

static_assert(sizeof OTA_PASS > 8, "set OTA_PASS in secrets.h to at least 8 characters");

const char VERSION[] = "0.1.0";

Supply supply;
Control control(supply);

void setup() {
  lineBegin();
  loadSaved(control.saved);
  WiFi.mode(WIFI_STA);
  WiFi.setSleepMode(WIFI_NONE_SLEEP);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  ArduinoOTA.setHostname("rk6006");  // also registers rk6006.local
  ArduinoOTA.setPassword(OTA_PASS);
  ArduinoOTA.onStart([] { control.off(UPDATING); });
  ArduinoOTA.begin();
  httpBegin(supply, control);
}

void loop() {
  static uint32_t lastPoll, lastRecord;
  ArduinoOTA.handle();
  httpLoop();
  portLoop(supply, control);
  if (millis() - lastPoll >= 400) {
    lastPoll = millis();
    control.tick();
  }
  if (millis() - lastRecord >= 1000) {
    lastRecord += 1000;
    httpRecord();
  }
}
#endif
