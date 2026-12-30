// secrets.h is optional: Wi-Fi can be set up from a phone, and updates installed from the panel.
#pragma once
#if __has_include("secrets.h")
#include "secrets.h"
#endif
#ifndef WIFI_SSID
#define WIFI_SSID ""
#define WIFI_PASS ""
#endif
#ifndef OTA_PASS
#define OTA_PASS ""  // no updates with pio over Wi-Fi
#endif
