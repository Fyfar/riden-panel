#include "control.h"
#include <math.h>

const Field FIELD[FIELDS] = {{"vset", R_VSET, 100}, {"iset", R_ISET, 1000}, {"ovp", R_OVP, 100}, {"ocp", R_OCP, 1000},
                             {"on", R_ON, 1}, {"boot", R_BOOT, 1}, {"buzz", R_BUZZ, 1}, {"light", R_LIGHT, 1}};
const uint32_t LOW_CURRENT_MS = 10000;  // how long the current must stay low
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
  if (!s.on()) {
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
    ahAtOn = s.reg32(R_MAH);
    lowSince = 0;
  }
  return true;
}

void Control::off(Why reason) {
  armed = false;
  step = -1;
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
  released = on;
  return true;
}

void Control::tick() {
  if (released || !poll()) return;
  for (float &p : progress) p = 0;
  if (!s.on()) return;
  if (pendingOff) return off(why);

  uint32_t mah = s.reg32(R_MAH);
  if (mah < ahAtOn) ahAtOn = 0;  // the supply restarted its counter
  if (s.regs[R_I] >= saved.ruleVal[BY_CURRENT] * 1000) lowSince = 0;
  else if (!lowSince) lowSince = stamp();
  const float now[RULES] = {(millis() - onSince) / 60000.0f / saved.ruleVal[BY_TIME],
                            (mah - ahAtOn) / 1000.0f / saved.ruleVal[BY_CHARGE],
                            lowSince ? float(millis() - lowSince) / LOW_CURRENT_MS : 0};
  for (int k = 0; k < RULES; k++) {
    if (!saved.ruleOn[k]) continue;
    progress[k] = now[k] > 1 ? 1 : now[k];
    if (now[k] >= 1) return off(Why(RULE_TIME + k));
  }

  if (step < 0 || millis() - stepAt < saved.step[step].secs * 1000) return;
  int next = step + 1;
  if (next >= saved.steps) {
    if (!loop) return off(FINISHED);
    next = 0;
  }
  if (applyStep(next)) {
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
  ok = ok && taken(want);  // before switching on
  ok = ok && (!starting || put(ON));
  if (want[ON] == 0) stopSequence();
  if (ok && want[ON] >= 0) ok = poll(true) || poll(true) || poll(true);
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
    if (!(q.v >= 0 && q.v <= s.acceptVolts() && lround(q.v * 100) < cut && q.i >= 0 && q.i <= MAX_AMPS + 1e-6 && q.secs >= 1))
      return k;
  }
  return -1;
}

bool Control::runSequence(bool repeat) {
  loop = repeat;
  if (!s.on()) return armed = true;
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
