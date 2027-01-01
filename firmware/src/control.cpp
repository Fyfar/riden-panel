#include "control.h"
#include <math.h>

const Field FIELD[FIELDS] = {{R_VSET, 100}, {R_ISET, 1000}, {R_OVP, 100}, {R_OCP, 1000}, {R_ON, 1}, {R_BOOT, 1}, {R_BUZZ, 1}, {R_LIGHT, 1}};
const uint32_t LOW_CURRENT_MS = 10000;  // how long the current must stay low
const uint32_t SETTLE_MS = 1500;        // the supply reports CC for up to 0.8 s while its voltage rises, even without a load
const uint32_t UNUSED_MS = 30000;       // a page asks twice a second, but not while it is hidden
const uint32_t LINK_LOST_MS = 5000;     // longer than any run of our own requests

double Control::maxOf(int field) const {
  // BOOT is "switch the output on at power-up": it can only be cleared.
  const double m[FIELDS] = {s.acceptVolts(), MAX_AMPS, MAX_OVP, MAX_OCP, 1, 0, 1, 5};
  return m[field];
}

bool Control::poll(bool all) {
  uint32_t before = resumedAt ? resumedAt : s.lastOk;
  if (!s.poll(all || resumedAt)) return false;
  resumedAt = 0;
  if (resting && (s.on() || s.regs[R_PROTECT])) {  // not our doing: the sequence ends
    stopSequence();
    wasOn = false;
  }
  if (!s.on() && !resting) {
    wasOn = pendingOff = false;
    step = -1;
    return true;
  }
  if (!before) off(RESTARTED);  // on before we were: nobody here is watching what it was doing
  else if (s.lastOk - before > LINK_LOST_MS) off(LINK_LOST);
  else if (!wasOn && !pendingOff) {
    wasOn = true;
    armed = false;  // on by a deliberate action, here or on the supply's own keypad
    why = NONE;
    onSince = millis();
    mahSeen = s.reg32(R_MAH);
    mahUsed = 0;
    lowSince = 0;
  }
  return true;
}

void Control::off(Why reason) {
  stopSequence();
  if (!pendingOff) why = reason;
  pendingOff = true;  // until a reading shows it off
  wasOn = false;
  if (s.write(R_ON, 0)) s.regs[R_ON] = 0;
}

bool Control::canRelease() const {
  bool rules = saved.ruleOn[BY_TIME] || saved.ruleOn[BY_CHARGE] || saved.ruleOn[BY_CURRENT];
  return !(armed || step >= 0 || pendingOff || (s.on() && rules));
}

bool Control::release(bool on) {
  if (on) {
    if (!canRelease()) return false;
  } else if (released) {
    resumedAt = stamp();  // our own silence is not a lost link
    wasOn = false;        // the keypad may have switched it since
  }
  released = byUser = on;
  return true;
}

void Control::attend(bool busy) {
  if (busy || (!released && !canRelease())) usedAt = stamp();
  bool wanted = saved.stayConnected || (usedAt && millis() - usedAt < UNUSED_MS);
  if (released) {
    if (wanted && !byUser) release(false);
  } else if (!wanted && s.online() && release(true)) {  // not while the supply is silent: its output may be on
    byUser = false;
    usedAt = 0;
  }
}

void Control::wake() {
  usedAt = stamp();
  if (!released || byUser || updating) return;
  release(false);
  tick();
}

void Control::tick() {
  if (released || !poll()) return;
  for (float &p : progress) p = 0;
  if (!s.on() && !resting) return;
  if (pendingOff) return off(why);

  uint32_t mah = s.reg32(R_MAH);
  mahUsed += mah < mahSeen ? mah : mah - mahSeen;  // less: the supply restarted its counter
  mahSeen = mah;
  if (resting || s.regs[R_I] >= saved.ruleVal[BY_CURRENT] * 1000) lowSince = 0;
  else if (!lowSince) lowSince = stamp();
  const float now[RULES] = {(millis() - onSince) / 60000.0f / saved.ruleVal[BY_TIME],
                            mahUsed / 1000.0f / saved.ruleVal[BY_CHARGE],
                            lowSince ? float(millis() - lowSince) / LOW_CURRENT_MS : 0};
  for (int k = 0; k < RULES; k++) {
    if (!saved.ruleOn[k]) continue;
    progress[k] = now[k] > 1 ? 1 : now[k];
    if (now[k] >= 1) return off(Why(RULE_TIME + k));
  }

  if (step < 0 || resting || !s.regs[R_CC]) ccSince = 0;
  else if (!ccSince) ccSince = stamp();
  // Lasting CC counts as well, or steps shorter than the settling would never be caught.
  if (saved.stopOnCc && ccSince && (millis() - stepAt >= SETTLE_MS || millis() - ccSince >= SETTLE_MS)) return off(SEQUENCE_CC);
  if (step < 0 || millis() - stepAt < saved.step[step].secs * 1000) return;
  int next = step + 1;
  if (next >= saved.steps) {
    if (atEnd == STAY_ON && !resting) return stopSequence();  // the output stays on, and auto-off goes on watching it
    if (atEnd != LOOP) return off(FINISHED);
    next = 0;
  }
  if (saved.step[next].off() ? resting || rest() : resting ? resume(next) : applyStep(next)) {
    step = next;
    stepAt = millis();
  } else off(UNCONFIRMED);
}

bool Control::fits(const int32_t (&want)[FIELDS]) const {
  bool starts = want[ON] == 1 && armed && want[VSET] < 0 && want[ISET] < 0;  // a manual setting cancels the sequence
  return !starts || badStep(saved, want[OVP]) < 0;
}

bool Control::change(const int32_t (&want)[FIELDS]) {
  if (!fits(want) || (want[ON] == 1 && updating)) return false;
  if (want[ON] == 1 && resting) stopSequence();  // a press during an Off step takes over
  if (want[ON] == 1 && pendingOff && (!poll() || s.on())) {  // still busy switching off
    off(why);
    return false;
  }
  if (want[VSET] >= 0 || want[ISET] >= 0) stopSequence();  // a manual change takes over
  auto put = [&](int k) { return want[k] < 0 || s.write(FIELD[k].reg, want[k]); };
  // A cutoff moves before its setpoint when rising and after it when falling, so a live output doesn't trip midway.
  auto pair = [&](int set, int cut, uint16_t oldCut) {
    return want[cut] > oldCut ? put(cut) && put(set) : put(set) && put(cut);
  };
  auto volts = [&] { return pair(VSET, OVP, s.prot[0]); };
  auto amps = [&] { return pair(ISET, OCP, s.prot[1]); };
  bool starting = want[ON] == 1 && !s.on(), sequence = starting && armed;
  // Off goes first and on goes last; a lower current limit goes before a voltage change.
  bool ok = want[ON] != 0 || put(ON);
  ok = ok && (want[ISET] >= 0 && want[ISET] < s.regs[R_ISET] ? amps() && volts() : volts() && amps());
  ok = ok && put(BOOT) && put(BUZZ) && put(LIGHT);
  ok = ok && (!sequence || applyStep(0));
  bool settings = false;
  for (int k = 0; k < FIELDS; k++) settings |= k != ON && want[k] >= 0;
  ok = ok && ((want[ON] == 0 && !settings) || taken(want));  // before switching on. Only off: nothing else to read back
  ok = ok && (!starting || put(ON));
  if (want[ON] == 0) stopSequence();
  if (ok && want[ON] == 1) ok = poll(true) || poll(true) || poll(true);
  if (ok && want[ON] == 0) ok = seenOff();
  if (starting) armed = false;
  if (!ok) {
    off(want[ON] == 0 ? NONE : UNCONFIRMED);  // even if it looks off: the switch-on may have arrived without its reply
    poll(true);
    return false;
  }
  if (want[ON] == 0) why = NONE;
  if (sequence && s.on()) {
    step = 0;
    stepAt = millis();
  }
  return true;
}

// The supply can confirm a value and still ignore it, so only a reading taken afterwards counts.
bool Control::seenOff() {
  for (int t = 0; t < 3; t++)
    if (poll() && !s.on()) return true;
  return false;
}

void Control::setRule(Rule r, bool on, float value) {
  saved.ruleOn[r] = on;
  saved.ruleVal[r] = value;
  if (r == BY_CURRENT) lowSince = 0;
}

bool Control::saveMemory(int n) {
  const uint16_t v[4] = {s.regs[R_VSET], s.regs[R_ISET], s.prot[0], s.prot[1]};
  for (int k = 0; k < 4; k++)
    if (!s.write(R_MEMORY + 4 * n + k, v[k])) {
      off(UNCONFIRMED);
      return false;
    }
  return true;
}

int Control::badStep(const Saved &all, int32_t cut) const {
  if (cut < 0) cut = s.prot[0];
  for (int k = 0; k < all.steps; k++) {
    const Step &q = all.step[k];
    if (q.off() && k > 0 && q.secs >= 1) continue;  // the first step is what the press switches on
    if (!(q.v >= 0 && q.v <= s.acceptVolts() && lround(q.v * 100) < cut && q.i >= 0 && q.i <= MAX_AMPS + 1e-6 && q.secs >= 1))
      return k;
  }
  return -1;
}

bool Control::runSequence(End then) {
  atEnd = then;
  runs++;
  if (!s.on()) {
    stopSequence();  // it may be in an Off step
    return armed = true;
  }
  if (!applyStep(0)) {
    off(UNCONFIRMED);
    return false;
  }
  step = 0;
  stepAt = millis();
  poll(true);
  return true;
}

// The supply can confirm a value and still ignore it, so read back what it really uses.
bool Control::taken(const int32_t (&want)[FIELDS]) {
  for (int t = 0; t < 3; t++) {
    if (!poll(true)) continue;
    bool same = true;
    for (int k = 0; k < FIELDS; k++)
      if (k != ON && want[k] >= 0 && s.held(FIELD[k].reg) != want[k]) same = false;
    if (same) return true;
  }
  return false;
}

// Lowers the current limit before touching the voltage, and raises it after.
bool Control::applyStep(int n) {
  uint16_t v = lround(saved.step[n].v * 100), i = lround(saved.step[n].i * 1000);
  if (!(i < s.regs[R_ISET] ? s.write(R_ISET, i) && s.write(R_VSET, v) : s.write(R_VSET, v) && s.write(R_ISET, i))) return false;
  int32_t want[FIELDS];
  for (int32_t &w : want) w = -1;
  want[VSET] = v;
  want[ISET] = i;
  return taken(want);
}

// wasOn stays set, so that auto-off counts on over the pause.
bool Control::rest() {
  for (int t = 0; t < 3; t++) {
    if (!s.write(R_ON, 0) || !poll(true)) continue;
    if (pendingOff) return false;
    if (s.on()) continue;
    wasOn = resting = !s.regs[R_PROTECT];  // tripped just now: the next poll ends the sequence
    return true;
  }
  return false;
}

bool Control::resume(int n) {
  if (updating || badStep(saved) >= 0 || !applyStep(n) || !resting) return false;  // the limits may have changed since the start
  resting = false;
  return s.write(R_ON, 1) && (poll(true) || poll(true) || poll(true)) && !pendingOff;
}
