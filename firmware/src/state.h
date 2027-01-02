// The answer to GET /api/state. No Arduino here: a test writes a sample that the page's tests read.
#pragma once
#include "control.h"
#include "log.h"

struct Board {  // what only the board itself knows
  const char *chip, *version, *ip, *setup, *setupPass, *reset;
  int rssi, tx, mqtt;
  bool txFull;
  uint32_t uptime, heap, erases;  // uptime in ms
};
const size_t STATE_SIZE = 1232;  // tested with the longest values
// Returns the length, as snprintf() does.
int stateJson(char (&out)[STATE_SIZE], const Supply &s, const Control &c, const Log &log, const Board &b);
