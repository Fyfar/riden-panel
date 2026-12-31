// What the board sends to an MQTT broker, and the settings for it. No Arduino here: the tests check every byte.
// MQTT 3.1.1, http://docs.oasis-open.org/mqtt/mqtt/v3.1.1/. Only sending: there is no packet to subscribe, and there must not be one.
#pragma once
#include <string.h>
#include "log.h"

struct Mqtt {  // kept in flash
  uint32_t magic;
  uint16_t port;
  char host[64], user[33], pass[65], prefix[36];  // no host: off
  // Filled by code: as initial values the whole block would be in RAM once more for every place that makes one.
  Mqtt() : magic(0x4D515431), port(1883), host(), user(), pass(), prefix() { memcpy(prefix, "riden", 6); }
};
static_assert(sizeof(Mqtt) == 204, "gaps would be compared too and cause needless writes to flash");

// Takes over new settings if all are right. nullptr or why not, a text in flash. pass: nullptr = keep the saved one.
const char *mqttSet(Mqtt &m, const char *host, const char *port, const char *user, const char *pass, const char *prefix);

const uint16_t KEEP_ALIVE = 60;  // seconds; the broker gives up after one and a half times this
const size_t MESSAGE = 320;      // enough for every packet
// Each returns its length, or 0 if it doesn't fit.
size_t connectPacket(uint8_t *out, size_t size, const Mqtt &m, const char *id);
size_t slotPacket(uint8_t *out, size_t size, const char *prefix, const LogSlot &slot, const Log &log, uint32_t row);
const uint8_t PING[] = {0xC0, 0}, BYE[] = {0xE0, 0};
