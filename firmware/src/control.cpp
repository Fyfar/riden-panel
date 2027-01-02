#include "control.h"
#include <math.h>

const Field FIELD[FIELDS] = {{R_VSET, 100}, {R_ISET, 1000}, {R_OVP, 100}, {R_OCP, 1000}, {R_ON, 1}, {R_BOOT, 1}, {R_BUZZ, 1}, {R_LIGHT, 1}};
const uint32_t LOW_CURRENT_MS = 10000;  // how long the current must stay low
const uint32_t SETTLE_MS = 1500;        // the supply reports CC for up to 0.8 s while its voltage rises, even without a load
const uint32_t UNUSED_MS = 30000;       // a page asks twice a second, but not while it is hidden
const uint32_t LINK_LOST_MS = 5000;     // longer than any run of our own requests
const uint16_t SMALL_LIMIT = 5;         // steps of the supply: up to here a real CC can read 0 A, so its word is taken

struct Quiet {  // while it exists
  bool &q;
  explicit Quiet(bool &quiet) : q(quiet) { q = true; }
  ~Quiet() { q = false; }
};

double Control::maxOf(int field) const {
  // BOOT is "switch the output on at power-up": it can only be cleared.
  const double m[FIELDS] = {s.acceptVolts(), s.model().maxAmps(), MAX_OVP, s.model().maxOcp(), 1, 0, 1, 5};
  return m[field];
}

bool Control::poll(bool all) {
  uint32_t before = resumedAt ? resumedAt : s.lastOk;
  if (!s.poll(all || resumedAt)) return false;
  // The supply also reports CC while nothing limits. Put right here, so that everything that reads it agrees.
  s.regs[R_CC] = s.regs[R_CC] && (s.regs[R_ISET] <= SMALL_LIMIT * s.model().step() || atLimit());
  note();
  resumedAt = 0;
  if (resting && (s.on() || s.regs[R_PROTECT])) {  // not our doing: the sequence ends
    stopSequence();
    wasOn = false;
  }
  if (!s.on() && !resting) {
    wasOn = pendingOff = false;
    step = -1;
    if (!quiet) noteEnd(NONE);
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

void Control::stopSequence(Why reason) {
  armed = resting = false;
  step = -1;
  ccSince = 0;
  noteEnd(reason);
}

// The output as this reading shows it. Who wanted that is known from before: a switch-on shows at once, an off when it is confirmed.
void Control::note() {
  const uint16_t trip = s.regs[R_PROTECT], v = s.regs[R_V], i = s.regs[R_I];
  const bool on = s.on(), changed = on != notedOn && !quiet, tripped = trip && trip != notedTrip;
  notedOn = on;
  notedTrip = trip;
  if (tripped) return events.add(Source(), EV_TRIP, (trip > 255 ? 255 : trip) | (s.regs[R_TEMP_NEG] ? 0 : s.regs[R_TEMP] & 0x7F) << 8, v, i);
  if (!changed) return;
  const Cause by = on ? onBy : offBy;
  const bool ours = by.at && (millis() - by.at < LINK_LOST_MS || (!on && pendingOff));
  // On: what it is set to, because the voltage has not risen yet.
  events.add(ours ? by.by : Source(), on ? EV_ON : EV_OFF, ours ? by.why : 0, on ? s.regs[R_VSET] : v, on ? s.regs[R_ISET] : i);
  onBy.at = offBy.at = 0;
}

void Control::noteStart() {
  noteEnd(NONE);
  notedRun = true;
  events.add(EV_SEQ_START, seq.count);
}

void Control::noteEnd(Why reason) {
  if (notedRun) events.add(EV_SEQ_END, reason);
  notedRun = false;
}

void Control::notice() {
  if (!linkAt) linkAt = stamp();  // the board itself took seconds to start
  if (s.troubles != notedTroubles) events.add(Source(), EV_COMM, s.trouble);
  notedTroubles = s.troubles;
  if (released || s.online()) {
    if (notedSilent && !released) events.add(Source(), EV_BACK);
    notedSilent = false;
    linkAt = millis();
  } else if (!notedSilent && millis() - linkAt >= 1000) {  // the first reading after connecting takes a moment
    notedSilent = true;
    events.add(Source(), EV_SILENT);
  }
}

void Control::off(Why reason) {
  stopSequence(reason);
  if (!pendingOff) why = reason, offBy = {events.by, reason, stamp()};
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
  if (on != released) events.add(on ? EV_DISCONNECTED : EV_CONNECTED);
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

  const bool settled = !ramping() && millis() - changedAt >= SETTLE_MS;
  if (step < 0 || resting || !s.regs[R_CC]) ccSince = 0;
  else if (!ccSince) ccSince = stamp();
  // Lasting CC counts as well, or ramps and steps shorter than the settling would never be caught.
  if (saved.stopOnCc && ccSince && (settled || millis() - ccSince >= SETTLE_MS)) return off(SEQUENCE_CC);
  if (step < 0) return;
  const uint32_t t = millis() - stepAt;
  bool done = t >= seq.step[step].ms;
  if (ramping() && !followRamp(t, done)) return off(UNCONFIRMED);
  if (done) nextStep();
}

void Control::nextStep() {
  const uint32_t end = stepAt + seq.step[step].ms;
  int next = step + 1;
  if (next >= int(seq.count)) {
    if (atEnd == STAY_ON && !resting) return stopSequence();  // the output stays on, and auto-off goes on watching it
    if (atEnd != LOOP) return off(FINISHED);
    next = 0;
  }
  bool ok;
  if (seq.step[next].kind == REST) ok = resting || rest();
  else if (resting) ok = resume(next);
  else ok = applyStep(next);
  if (!ok) return off(UNCONFIRMED);
  // Changing a step takes about a second. Counted from the plan, or a long sequence would end minutes late. But a step
  // that would lose more than half of its time to that gets all of it.
  const bool late = millis() - end > seq.step[next].ms / 2;
  begin(next, late ? millis() : end);
}

bool Control::fits(const int32_t (&want)[FIELDS]) const {
  bool starts = want[ON] == 1 && armed && want[VSET] < 0 && want[ISET] < 0;  // a manual setting cancels the sequence
  return !starts || badStep(seq, want[OVP]) < 0;
}

bool Control::change(const int32_t (&want)[FIELDS]) {
  if (!fits(want) || (want[ON] == 1 && updating)) return false;
  if (want[ON] == 1 && resting) stopSequence();  // a press during an Off step takes over
  if (want[ON] == 1 && pendingOff && (!poll() || s.on())) {  // still busy switching off
    off(why);
    return false;
  }
  if (want[VSET] >= 0 || want[ISET] >= 0) {  // a manual change takes over
    stopSequence();
    glide.any = false;
  }
  auto put = [&](int k) { return want[k] < 0 || s.write(FIELD[k].reg, want[k]); };
  // A cutoff moves before its setpoint when rising and after it when falling, so a live output doesn't trip midway.
  auto pair = [&](int set, int cut, uint16_t oldCut) {
    return want[cut] > oldCut ? put(cut) && put(set) : put(set) && put(cut);
  };
  auto volts = [&] { return pair(VSET, OVP, s.prot[0]); };
  auto amps = [&] { return pair(ISET, OCP, s.prot[1]); };
  bool starting = want[ON] == 1 && !s.on(), sequence = starting && armed;
  // Off goes first and on goes last; a lower current limit goes before a voltage change.
  if (want[ON] == 0 && !pendingOff) offBy = {events.by, NONE, stamp()};
  bool ok = want[ON] != 0 || put(ON);
  ok = ok && (want[ISET] >= 0 && want[ISET] < s.regs[R_ISET] ? amps() && volts() : volts() && amps());
  ok = ok && put(BOOT) && put(BUZZ) && put(LIGHT);
  ok = ok && (!sequence || applyStep(0));
  bool settings = false;
  for (int k = 0; k < FIELDS; k++) settings |= k != ON && want[k] >= 0;
  ok = ok && ((want[ON] == 0 && !settings) || taken(want));  // before switching on. Only off: nothing else to read back
  if (starting) onBy = {events.by, NONE, stamp()};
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
  if (want[VSET] >= 0 || want[ISET] >= 0) events.add(EV_SET, 0, s.regs[R_VSET], s.regs[R_ISET]);
  if (want[OVP] >= 0 || want[OCP] >= 0) events.add(EV_CUTOFFS, 0, s.prot[0], s.prot[1]);
  if (sequence && s.on()) begin(0, millis()), noteStart();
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

// A ramp stays between its ends, and the one before it is checked too.
int Control::badStep(const Steps &all, int32_t cut) const {
  if (cut < 0) cut = s.prot[0];
  for (int k = 0; k < int(all.count); k++) {
    const Step &q = all.step[k];
    if (q.kind == REST && k > 0 && q.ms >= 1000) continue;  // the first step is what the press switches on
    if (q.kind == REST || q.v > s.acceptVolts() * 100 + 1e-6 || q.v >= cut || q.i > maxOf(ISET) * 1000 + 1e-6 || q.i % s.model().step() || q.ms < 1000) return k;
  }
  return -1;
}

bool Control::runSequence(End then) {
  if (!seq.count) return false;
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
  begin(0, millis());
  noteStart();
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

// Measured with 4 ohm and limits from 3 to 400 mA: at a real limit the current is at most 4 mA below it. CC that means nothing came
// with at least 12 mA less, but for limits of 10 mA and below, where no current at all would be within the margin. Of 2 mA the supply shows 0.
bool Control::atLimit() const {
  const int limit = s.regs[R_ISET], i = s.regs[R_I], least = SMALL_LIMIT * s.model().step(), margin = limit > 50 * least ? limit / 50 : least;
  return i > 0 && i + margin >= limit;
}

// A ramp goes on from where the step before it ended. First, also in each round, and after an Off step it starts from 0 V.
void Control::startOf(int n, uint16_t &v, uint16_t &i) const {
  const Step &q = seq.step[n], *before = n ? &q - 1 : nullptr;
  const bool zero = !before || before->kind == REST;
  v = q.kind == HOLD ? q.v : zero ? 0 : before->v;
  i = q.kind == HOLD || zero ? q.i : before->i;
}

bool Control::applyStep(int n) {
  uint16_t v, i;
  startOf(n, v, i);
  int32_t want[FIELDS];
  for (int32_t &w : want) w = -1;
  want[VSET] = v, want[ISET] = i;
  if (!send(v, i) || !taken(want)) return false;
  glide = Glide();
  if (seq.step[n].kind == RAMP) glide.any = true, glide.v = glide.seenV = v, glide.i = glide.seenI = i;
  return true;
}

// One change a second, by the time since the step began. Each has to show in the next readings, or the output goes off.
// t: the time since then. done: it is over. Stays true only once the supply has shown the last values.
bool Control::followRamp(uint32_t t, bool &done) {
  const bool shown = s.regs[R_VSET] == glide.v && s.regs[R_ISET] == glide.i;
  if (shown) glide.misses = 0, glide.seenV = glide.v, glide.seenI = glide.i;
  else if (++glide.misses > 3) return false;
  const Step &q = seq.step[step];
  const uint32_t second = t / 1000;
  const double part = done ? 1 : double(t) / q.ms;
  done = done && shown && glide.v == q.v && glide.i == q.i;
  if (done || (shown && second == glide.second && part < 1)) return true;
  uint16_t v, i;
  startOf(step, v, i);
  const int size = s.model().step();
  glide.v = lround(v + (q.v - v) * part), glide.i = lround((i + (q.i - i) * part) / size) * size, glide.second = second;
  return send(glide.v, glide.i);
}

// Writes only what differs. A lower current limit goes before the voltage, a higher one after it.
bool Control::send(uint16_t v, uint16_t i) {
  const uint16_t old = s.regs[R_ISET];
  return (i >= old || s.write(R_ISET, i)) && (v == s.regs[R_VSET] || s.write(R_VSET, v)) && (i <= old || s.write(R_ISET, i));
}

// wasOn stays set, so that auto-off counts on over the pause.
bool Control::rest() {
  const Quiet _(quiet);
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
  if (updating || badStep(seq) >= 0 || !applyStep(n) || !resting) return false;  // the limits may have changed since the start
  const Quiet _(quiet);
  resting = false;
  return s.write(R_ON, 1) && (poll(true) || poll(true) || poll(true)) && !pendingOff;
}
