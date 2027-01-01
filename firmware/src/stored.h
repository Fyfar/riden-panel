// Where the settings and the steps are in flash, and how those of older versions are taken over. No Arduino here: the tests run this.
#pragma once
#include <math.h>
#include "control.h"

const int SAVED_AT = 0, STEPS_AT = 688;

struct OldSaved {  // up to version 0.3: with the steps in it, as volts, amps and seconds; -1 V = off
  uint32_t magic;
  bool ruleOn[RULES];
  float ruleVal[RULES];
  uint8_t steps;
  struct { float v, i, secs; } step[10];
  bool scpiPort, stopOnCc, stayConnected;
};
static_assert(sizeof(OldSaved) == 148, "this is what older versions have written");

inline bool sound(const Steps &q) {
  if (q.magic != Steps().magic || q.count > MAX_STEPS || (q.count && q.step[0].kind == REST)) return false;
  for (uint32_t k = 0; k < q.count; k++)
    if (q.step[k].kind > REST) return false;
  return true;
}

// get(at, x) reads x, put(at, x) writes it at once. Leaves the defaults when nothing valid is stored.
template <typename Get, typename Put> void loadStored(Get get, Put put, Saved &saved, Steps &steps) {
  Steps own;
  get(STEPS_AT, own);
  const bool have = sound(own);
  if (have) steps = own;
  Saved s;
  const uint32_t magic = s.magic;
  get(SAVED_AT, s);
  if (s.magic == magic) {
    saved = s;
    return;
  }
  OldSaved old;
  get(SAVED_AT, old);
  if (old.magic < 0x524B3031 || old.magic > 0x524B3034 || !old.steps || old.steps > 10) return;
  for (int k = 0; k < RULES; k++) saved.ruleOn[k] = old.ruleOn[k], saved.ruleVal[k] = old.ruleVal[k];
  saved.scpiPort = old.magic > 0x524B3031 && old.scpiPort;  // each of these came with a later version
  saved.stopOnCc = old.magic > 0x524B3032 && old.stopOnCc;
  saved.stayConnected = old.magic > 0x524B3033 && old.stayConnected;
  if (have) return;
  steps.count = old.steps;
  for (int k = 0; k < old.steps; k++) {
    auto &q = old.step[k];
    steps.step[k] = q.v < 0 ? Step::rest(q.secs) : Step::hold(q.v, q.i, q.secs);
  }
  put(STEPS_AT, steps);  // now: the next change of a setting writes over the old record, and they would be gone
}
