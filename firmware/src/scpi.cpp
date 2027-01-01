#include "scpi.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>

extern const char VERSION[];

static const char UNFIT[] = "a step of the waiting sequence is beyond the present limits";

static Scpi &self(scpi_t *x) { return *static_cast<Scpi *>(x->user_context); }

scpi_result_t Scpi::error(int code, const char *text) {
  if (!dry) failed = true;  // it passed the check but could not be done: skip the rest of the line
  SCPI_ErrorPushEx(&ctx, code, const_cast<char *>(text), strlen(text));
  return SCPI_RES_ERR;
}

void Scpi::stage(int field, int32_t value) {
  if (want[field] >= 0) flush();  // set twice in one line: keep the order
  want[field] = value;
}

bool Scpi::flush() {
  bool any = false, ok = true;
  for (int32_t w : want) any |= w >= 0;
  if (!any || idle()) return !failed;
  if (want[ON] == 0 && c.released) {  // off must work even while the keypad has the supply
    c.release(false);
    c.off(NONE);  // before the first reading, which takes longer
    c.tick();
  }
  if (!s.online()) {
    if (want[ON] == 0) c.off(NONE);  // remembered until the supply answers
    error(SCPI_ERROR_HARDWARE_MISSING, "the supply is not answering");
    ok = false;
  } else if (!c.fits(want)) {
    error(SCPI_ERROR_SETTINGS_CONFLICT, UNFIT);
    ok = false;
  } else if (!c.change(want)) {
    error(SCPI_ERROR_HARDWARE_ERROR, want[ON] == 0 ? "the supply did not confirm that the output is off, the panel keeps trying"
                                                   : "the supply did not take the change, the output is switched off");
    ok = false;
  }
  for (int32_t &w : want) w = -1;
  fresh = false;
  failed |= !ok;
  return ok;
}

// ---------- helpers for the commands
static scpi_result_t say(scpi_t *x, const char *format, double value) {
  char b[24];
  int n = snprintf(b, sizeof b, format, value);
  SCPI_ResultCharacters(x, b, n);
  return SCPI_RES_OK;
}

// Can the supply be told anything now?
static bool ready(scpi_t *x) {
  Scpi &q = self(x);
  if (q.c.updating) q.error(SCPI_ERROR_SETTINGS_CONFLICT, "an update is being installed");
  else if (q.c.released && !q.remote) q.error(SCPI_ERROR_SETTINGS_CONFLICT, "the supply was disconnected, send SYST:REM first");
  else if (!q.c.released && !q.s.online()) q.error(SCPI_ERROR_HARDWARE_MISSING, "the supply is not answering");
  else return true;
  return false;
}

const int32_t OFF_WORD = 100;  // not one of the parser's own
static const scpi_choice_def_t STEP_VOLTS[] = {{"MINimum", SCPI_NUM_MIN}, {"MAXimum", SCPI_NUM_MAX}, {"OFF", OFF_WORD}, SCPI_CHOICE_LIST_END};

static bool number(scpi_t *x, const char *name, scpi_unit_t unit, double min, double max, double &value, bool mandatory = true,
                   const scpi_choice_def_t *words = scpi_special_numbers_def) {
  scpi_number_t n;
  if (!SCPI_ParamNumber(x, words, &n, mandatory)) return false;
  if (n.special) {
    if (n.content.tag == OFF_WORD) {
      value = -1;
      return true;
    }
    if (n.content.tag != SCPI_NUM_MIN && n.content.tag != SCPI_NUM_MAX) {
      self(x).error(SCPI_ERROR_ILLEGAL_PARAMETER_VALUE, name);
      return false;
    }
    value = n.content.tag == SCPI_NUM_MIN ? min : max;
    return true;
  }
  value = n.content.value;
  if (n.unit != SCPI_UNIT_NONE && n.unit != unit) {
    self(x).error(SCPI_ERROR_INVALID_SUFFIX, name);
    return false;
  }
  if (value >= min && value <= max + 1e-6) return true;  // also false for NaN
  char b[72];
  snprintf(b, sizeof b, "%s must be %g to %g", name, min, max);
  self(x).error(SCPI_ERROR_DATA_OUT_OF_RANGE, b);
  return false;
}

// Before an answer: carry out what came earlier in the line.
#define ANSWER(x)            \
  Scpi &q = self(x);         \
  if (!q.flush() || q.idle()) return SCPI_RES_OK
// Before an action: the same, once its parameters are known to be good.
#define ACT(x) ANSWER(x)

// ---------- settings
struct Setting { const char *name; scpi_unit_t unit; const char *format; };
static const Setting SETTING[] = {{"voltage", SCPI_UNIT_VOLT, "%.2f"}, {"current", SCPI_UNIT_AMPER, "%.3f"},
                                  {"over-voltage cutoff", SCPI_UNIT_VOLT, "%.2f"}, {"over-current cutoff", SCPI_UNIT_AMPER, "%.3f"}};

template <int K> static scpi_result_t set(scpi_t *x) {
  double v;
  double max = K == VSET ? self(x).s.maxVolts() : self(x).c.maxOf(K);
  if (!number(x, SETTING[K].name, SETTING[K].unit, 0, max, v) || !ready(x)) return SCPI_RES_ERR;
  self(x).stage(K, lround(v * FIELD[K].scale));
  return SCPI_RES_OK;
}

template <int K> static scpi_result_t get(scpi_t *x) {
  ANSWER(x);
  return say(x, SETTING[K].format, double(q.s.held(FIELD[K].reg)) / FIELD[K].scale);
}

static scpi_result_t apply(scpi_t *x) {
  scpi_result_t r = set<VSET>(x);
  return r == SCPI_RES_OK ? set<ISET>(x) : r;
}
static scpi_result_t applyQ(scpi_t *x) { return get<VSET>(x), get<ISET>(x); }

template <int K> static scpi_result_t flag(scpi_t *x) {
  scpi_bool_t on;
  if (!SCPI_ParamBool(x, &on, TRUE) || !ready(x)) return SCPI_RES_ERR;
  if (K == BOOT && on) return self(x).error(SCPI_ERROR_DATA_OUT_OF_RANGE, "it can only be switched off");
  self(x).stage(K, on);
  return SCPI_RES_OK;
}
template <int K> static scpi_result_t flagQ(scpi_t *x) {
  ANSWER(x);
  return say(x, "%.0f", q.s.held(FIELD[K].reg) != 0);
}

static scpi_result_t light(scpi_t *x) {
  double v;
  if (!number(x, "brightness", SCPI_UNIT_NONE, 0, 5, v) || !ready(x)) return SCPI_RES_ERR;
  self(x).stage(LIGHT, lround(v));
  return SCPI_RES_OK;
}
static scpi_result_t lightQ(scpi_t *x) {
  ANSWER(x);
  return say(x, "%.0f", q.s.held(R_LIGHT));
}

// ---------- output
static scpi_result_t output(scpi_t *x) {
  scpi_bool_t on;
  if (!SCPI_ParamBool(x, &on, TRUE) || (on && !ready(x))) return SCPI_RES_ERR;
  self(x).stage(ON, on);
  return SCPI_RES_OK;
}
static scpi_result_t modeQ(scpi_t *x) {
  ANSWER(x);
  const char *m = !q.s.on() ? "OFF" : q.s.regs[R_CC] ? "CC" : "CV";
  SCPI_ResultCharacters(x, m, strlen(m));
  return SCPI_RES_OK;
}
static scpi_result_t reasonQ(scpi_t *x) {
  static const char *const WHY[] = {"NONE", "TIME", "CHARGE", "CURRENT", "FINISHED", "RESTART", "LINK", "UNCONFIRMED", "UPDATE", "CC"};
  ANSWER(x);
  const char *m = q.s.on() ? "NONE" : q.s.regs[R_PROTECT] == 1 ? "OVP" : q.s.regs[R_PROTECT] == 2 ? "OCP" : WHY[q.c.why];
  SCPI_ResultCharacters(x, m, strlen(m));
  return SCPI_RES_OK;
}
template <int CODE> static scpi_result_t trippedQ(scpi_t *x) {
  ANSWER(x);
  return say(x, "%.0f", q.s.regs[R_PROTECT] == CODE);
}

// ---------- readings: MEASure asks the supply, FETCh repeats the last reading
template <int WHAT, bool FRESH> static scpi_result_t reading(scpi_t *x) {
  if (!ready(x)) return SCPI_RES_ERR;
  ANSWER(x);
  if (FRESH && !q.fresh) {
    uint32_t last = q.s.lastOk;
    for (int t = 0; t < 3 && q.s.lastOk == last; t++) q.c.tick();
    if (q.s.lastOk == last) {
      q.failed = true;
      return q.error(SCPI_ERROR_HARDWARE_MISSING, "the supply is not answering");
    }
    q.fresh = true;
  }
  double v = q.s.regs[R_V] / 100.0, i = q.s.regs[R_I] / 1000.0, p = q.s.reg32(R_P) / 100.0;
  switch (WHAT) {
    case 'v': return say(x, "%.2f", v);
    case 'i': return say(x, "%.3f", i);
    case 'p': return say(x, "%.2f", p);
    case 'a': return say(x, "%.2f", v), say(x, "%.3f", i), say(x, "%.2f", p);
    case 'n': return say(x, "%.2f", q.s.regs[R_VIN] / 100.0);
    case 'c': return say(x, "%.3f", q.s.reg32(R_MAH) / 1000.0);
    case 'e': return say(x, "%.3f", q.s.reg32(R_MWH) / 1000.0);
    default: return say(x, "%.0f", q.s.regs[R_TEMP_NEG] ? -q.s.regs[R_TEMP] : q.s.regs[R_TEMP]);
  }
}

// ---------- auto-off
static const struct { const char *name; scpi_unit_t unit; double max; } RULE[RULES] = {
    {"minutes", SCPI_UNIT_NONE, 10000}, {"charge in Ah", SCPI_UNIT_NONE, 1000}, {"current", SCPI_UNIT_AMPER, MAX_AMPS}};

template <int R> static scpi_result_t rule(scpi_t *x) {
  double v;
  if (!number(x, RULE[R].name, RULE[R].unit, 0.001, RULE[R].max, v)) return SCPI_RES_ERR;
  ACT(x);
  q.c.setRule(Rule(R), q.c.saved.ruleOn[R], v);
  q.keep = true;
  return SCPI_RES_OK;
}
template <int R> static scpi_result_t ruleQ(scpi_t *x) {
  ANSWER(x);
  return say(x, "%.3f", q.c.saved.ruleVal[R]);
}
template <int R> static scpi_result_t ruleOn(scpi_t *x) {
  scpi_bool_t on;
  if (!SCPI_ParamBool(x, &on, TRUE)) return SCPI_RES_ERR;
  ACT(x);
  q.c.setRule(Rule(R), on, q.c.saved.ruleVal[R]);
  q.keep = true;
  return SCPI_RES_OK;
}
template <int R> static scpi_result_t ruleOnQ(scpi_t *x) {
  ANSWER(x);
  return say(x, "%.0f", q.c.saved.ruleOn[R]);
}

// ---------- sequence
static bool editable(Scpi &p) {
  if (!(p.dry ? p.busy : p.c.armed || p.c.step >= 0)) return true;
  p.error(SCPI_ERROR_SETTINGS_CONFLICT, "stop the sequence first");
  return false;
}
static bool room(Scpi &p, const Steps &n, bool rest) {
  if (n.count == MAX_STEPS) p.error(SCPI_ERROR_TOO_MUCH_DATA, "a sequence has 30 steps at most");
  else if (rest && !n.count) p.error(SCPI_ERROR_ILLEGAL_PARAMETER_VALUE, "the first step can't be OFF");
  else return true;
  return false;
}
static scpi_result_t take(scpi_t *x, const Steps &n) {
  if (!editable(self(x))) return SCPI_RES_ERR;
  if (self(x).dry) self(x).checked = n;
  ACT(x);
  q.c.seq = n;
  q.keep = true;
  return SCPI_RES_OK;
}
static scpi_result_t steps(scpi_t *x) {
  Scpi &p = self(x);
  Steps n;
  n.count = 0;
  double v, i, secs;
  while (number(x, "step voltage", SCPI_UNIT_VOLT, 0, 60, v, n.count == 0, STEP_VOLTS)) {
    if (!number(x, "step current", SCPI_UNIT_AMPER, 0, MAX_AMPS, i) || !number(x, "step seconds", SCPI_UNIT_SECOND, 1, 86400, secs))
      return SCPI_RES_ERR;
    if (!room(p, n, v < 0)) return SCPI_RES_ERR;
    n.step[n.count++] = v < 0 ? Step::rest(secs) : Step::hold(v, i, secs);
  }
  if (!n.count || SCPI_ParamErrorOccurred(x)) return SCPI_RES_ERR;
  return take(x, n);
}
// Asked again and again in one line, the steps would use up the memory.
static bool tellable(Scpi &p, uint32_t count) {
  if (!p.dry || (p.told += count) <= MAX_STEPS) return true;
  p.error(SCPI_ERROR_TOO_MUCH_DATA, "a line can ask for 30 steps at most");
  return false;
}
static scpi_result_t stepsQ(scpi_t *x) {
  const Steps &n = self(x).plan();
  for (uint32_t k = 0; k < n.count; k++)
    if (n.step[k].kind == RAMP) return self(x).error(SCPI_ERROR_SETTINGS_CONFLICT, "the sequence has a ramp, ask SEQ:STEP?");
  if (!tellable(self(x), n.count)) return SCPI_RES_ERR;
  ANSWER(x);
  for (uint32_t k = 0; k < n.count; k++) {
    const Step &p = n.step[k];
    if (p.kind == REST) SCPI_ResultCharacters(x, "OFF", 3);
    else say(x, "%.2f", p.v / 100.0);
    say(x, "%.3f", p.i / 1000.0), say(x, "%.8g", p.ms / 1000.0);
  }
  if (!n.count) SCPI_ResultCharacters(x, "", 0);
  return SCPI_RES_OK;
}
static scpi_result_t clearSteps(scpi_t *x) {
  Steps n;
  n.count = 0;
  return take(x, n);
}
// As sent or not at all: a value that the supply can't hold exactly is refused.
static bool exact(scpi_t *x, const char *name, double value, double scale) {
  if (fabs(value * scale - lround(value * scale)) < 1e-6 * scale) return true;
  char b[72];
  snprintf(b, sizeof b, "%s has steps of %g", name, 1 / scale);
  self(x).error(SCPI_ERROR_DATA_OUT_OF_RANGE, b);
  return false;
}
static scpi_result_t addStep(scpi_t *x) {
  static const scpi_choice_def_t KINDS[] = {{"HOLD", HOLD}, {"RAMP", RAMP}, {"OFF", REST}, SCPI_CHOICE_LIST_END};
  int32_t kind;
  double v = 0, i = 0, secs;
  if (!SCPI_ParamChoice(x, KINDS, &kind, TRUE)) return SCPI_RES_ERR;
  if (kind != REST && !(number(x, "step voltage", SCPI_UNIT_VOLT, 0, 60, v) && exact(x, "step voltage", v, 100) &&
                        number(x, "step current", SCPI_UNIT_AMPER, 0, MAX_AMPS, i) && exact(x, "step current", i, 1000)))
    return SCPI_RES_ERR;
  if (!number(x, "step seconds", SCPI_UNIT_SECOND, 1, 86400, secs) || !exact(x, "step seconds", secs, 1000)) return SCPI_RES_ERR;
  Steps n = self(x).plan();
  if (!room(self(x), n, kind == REST)) return SCPI_RES_ERR;
  n.step[n.count++] = Step::of(Kind(kind), v, i, secs);
  return take(x, n);
}
// SEQ:STEP? all steps, SEQ:STEP? n one of them, as SEQ:ADD takes them.
static scpi_result_t stepQ(scpi_t *x) {
  const Steps &n = self(x).plan();
  int32_t one = 0;
  const bool asked = SCPI_ParamInt32(x, &one, FALSE);
  if (!asked && SCPI_ParamErrorOccurred(x)) return SCPI_RES_ERR;
  if (asked && (one < 1 || one > int32_t(n.count))) return self(x).error(SCPI_ERROR_DATA_OUT_OF_RANGE, "there is no such step");
  if (!tellable(self(x), asked ? 1 : n.count)) return SCPI_RES_ERR;
  ANSWER(x);
  std::string all;
  for (uint32_t k = asked ? one - 1 : 0; k < (asked ? uint32_t(one) : n.count); k++) {
    const Step &p = n.step[k];
    char b[40];
    if (p.kind == REST) snprintf(b, sizeof b, "OFF,%.8g", p.ms / 1000.0);
    else snprintf(b, sizeof b, "%s,%.2f,%.3f,%.8g", p.kind == RAMP ? "RAMP" : "HOLD", p.v / 100.0, p.i / 1000.0, p.ms / 1000.0);
    if (!all.empty()) all += ';';
    all += b;
  }
  SCPI_ResultCharacters(x, all.data(), all.size());
  return SCPI_RES_OK;
}
static scpi_result_t countQ(scpi_t *x) {
  ANSWER(x);
  return say(x, "%.0f", q.c.seq.count);
}
static scpi_result_t stopOnCc(scpi_t *x) {
  scpi_bool_t on;
  if (!SCPI_ParamBool(x, &on, TRUE)) return SCPI_RES_ERR;
  ACT(x);
  q.c.saved.stopOnCc = on;
  q.keep = true;
  return SCPI_RES_OK;
}
static scpi_result_t stopOnCcQ(scpi_t *x) {
  ANSWER(x);
  return say(x, "%.0f", q.c.saved.stopOnCc);
}
static scpi_result_t runSteps(scpi_t *x) {
  static const scpi_choice_def_t HOW[] = {{"ONCE", ONCE}, {"LOOP", LOOP}, {"KEEP", STAY_ON}, SCPI_CHOICE_LIST_END};
  int32_t end = ONCE;
  if (!SCPI_ParamChoice(x, HOW, &end, FALSE) && SCPI_ParamErrorOccurred(x)) return SCPI_RES_ERR;
  if (!ready(x)) return SCPI_RES_ERR;
  Scpi &p = self(x);
  if (!p.plan().count) return p.error(SCPI_ERROR_SETTINGS_CONFLICT, "the sequence has no steps");
  int bad = p.c.badStep(p.plan(), p.want[OVP]);
  if (bad >= 0) {
    char b[80];
    snprintf(b, sizeof b, "step %d is beyond what the supply can do or its over-voltage cutoff", bad + 1);
    return p.error(SCPI_ERROR_SETTINGS_CONFLICT, b);
  }
  p.busy = true;
  ACT(x);
  q.fresh = false;
  if (q.c.runSequence(End(end))) return SCPI_RES_OK;
  q.failed = true;
  return q.error(SCPI_ERROR_HARDWARE_ERROR, "the supply did not take the change, the output is switched off");
}
static scpi_result_t stopSteps(scpi_t *x) {
  self(x).busy = false;
  ACT(x);
  q.c.stopSequence();
  return SCPI_RES_OK;
}
static scpi_result_t sequenceQ(scpi_t *x) {  // IDLE, WAIT, or the number of the running step
  ANSWER(x);
  if (q.c.step >= 0) return say(x, "%.0f", q.c.step + 1);
  SCPI_ResultCharacters(x, q.c.armed ? "WAIT" : "IDLE", 4);
  return SCPI_RES_OK;
}

// ---------- memories, keypad, common commands
static scpi_result_t save(scpi_t *x) {
  double n;
  if (!number(x, "memory", SCPI_UNIT_NONE, 1, 9, n) || !ready(x)) return SCPI_RES_ERR;
  ACT(x);
  if (q.c.saveMemory(lround(n))) return SCPI_RES_OK;
  q.failed = true;
  return q.error(SCPI_ERROR_HARDWARE_ERROR, "the supply did not store the memory, the output is switched off");
}
static scpi_result_t recall(scpi_t *x) {  // voltage and current only: the cutoffs protect what is connected
  double n;
  if (!number(x, "memory", SCPI_UNIT_NONE, 1, 9, n) || !ready(x)) return SCPI_RES_ERR;
  Scpi &q = self(x);
  if (q.failed) return SCPI_RES_OK;
  uint16_t m[2];
  if (!q.s.read(R_MEMORY + 4 * lround(n), 2, m) && !q.s.read(R_MEMORY + 4 * lround(n), 2, m))
    return q.error(SCPI_ERROR_HARDWARE_MISSING, "the supply is not answering");
  if (m[0] / 100.0 > q.s.maxVolts()) return q.error(SCPI_ERROR_SETTINGS_CONFLICT, "the input voltage is too low for this memory");
  q.stage(VSET, m[0]);
  q.stage(ISET, m[1]);
  return SCPI_RES_OK;
}
static scpi_result_t local(scpi_t *x) {
  Scpi &p = self(x);
  if (p.c.updating) return p.error(SCPI_ERROR_SETTINGS_CONFLICT, "an update is being installed");
  bool pending = false;  // earlier parts of the line may still change the answer
  for (int32_t w : p.want) pending |= w >= 0;
  if (p.dry && !pending && !p.c.canRelease())
    return p.error(SCPI_ERROR_SETTINGS_CONFLICT, "auto-off or a sequence is active and can't work while disconnected");
  ACT(x);
  if (!q.s.online() && !q.c.released) return q.error(SCPI_ERROR_HARDWARE_MISSING, "the supply is not answering");
  if (!q.c.release(true)) return q.error(SCPI_ERROR_SETTINGS_CONFLICT, "auto-off or a sequence is active and can't work while disconnected");
  return SCPI_RES_OK;
}
static scpi_result_t remote(scpi_t *x) {
  self(x).remote = true;
  ACT(x);
  q.c.release(false);
  q.c.tick();
  return SCPI_RES_OK;
}
static scpi_result_t lockQ(scpi_t *x) {  // as of the last reading
  ANSWER(x);
  return say(x, "%.0f", !q.c.released && q.s.regs[R_LOCK]);
}
static scpi_result_t reset(scpi_t *x) {  // output off, sequence and auto-off cleared; the settings stay
  self(x).stage(ON, 0);
  self(x).busy = false;
  ACT(x);
  q.c.stopSequence();
  for (int r = 0; r < RULES; r++) q.c.setRule(Rule(r), false, q.c.saved.ruleVal[r]);
  q.keep = true;
  return SCPI_RES_OK;
}
static scpi_result_t identityQ(scpi_t *x) {
  ANSWER(x);
  char b[64];
  int n = snprintf(b, sizeof b, "Riden,RK6006,%lu,%s", (unsigned long)q.s.reg32(R_SERIAL), VERSION);
  SCPI_ResultCharacters(x, b, n);
  return SCPI_RES_OK;
}
template <scpi_result_t (*FN)(scpi_t *)> static scpi_result_t common(scpi_t *x) {
  ANSWER(x);
  return FN(x);
}
template <scpi_result_t (*FN)(scpi_t *)> static scpi_result_t commonNumber(scpi_t *x) {
  if (self(x).idle()) {
    int32_t n;
    return SCPI_ParamInt32(x, &n, TRUE) ? SCPI_RES_OK : SCPI_RES_ERR;
  }
  return FN(x);
}

#define PAIR(name, set, get) {name, set, 0}, {name "?", get, 0}
// In flash, which can only be read in whole words. The patterns are read byte by byte, so they stay in RAM.
static_assert(!USE_COMMAND_PARAMS, "its 16-bit field can't be read from flash");
static const scpi_command_t COMMANDS[] PROGMEM = {
    PAIR("[SOURce]:VOLTage[:LEVel][:IMMediate][:AMPLitude]", set<VSET>, get<VSET>),
    PAIR("[SOURce]:CURRent[:LEVel][:IMMediate][:AMPLitude]", set<ISET>, get<ISET>),
    PAIR("[SOURce]:VOLTage:PROTection[:LEVel]", set<OVP>, get<OVP>),
    PAIR("[SOURce]:CURRent:PROTection[:LEVel]", set<OCP>, get<OCP>),
    {"[SOURce]:VOLTage:PROTection:TRIPped?", trippedQ<1>, 0},
    {"[SOURce]:CURRent:PROTection:TRIPped?", trippedQ<2>, 0},
    PAIR("APPLy", apply, applyQ),
    PAIR("OUTPut[:STATe]", output, flagQ<ON>),
    {"OUTPut:MODE?", modeQ, 0},
    {"OUTPut:OFF:REASon?", reasonQ, 0},
    PAIR("OUTPut:PON[:STATe]", flag<BOOT>, flagQ<BOOT>),
    PAIR("OUTPut:AUTO:TIME", rule<BY_TIME>, ruleQ<BY_TIME>),
    PAIR("OUTPut:AUTO:TIME:STATe", ruleOn<BY_TIME>, ruleOnQ<BY_TIME>),
    PAIR("OUTPut:AUTO:CHARge", rule<BY_CHARGE>, ruleQ<BY_CHARGE>),
    PAIR("OUTPut:AUTO:CHARge:STATe", ruleOn<BY_CHARGE>, ruleOnQ<BY_CHARGE>),
    PAIR("OUTPut:AUTO:CURRent", rule<BY_CURRENT>, ruleQ<BY_CURRENT>),
    PAIR("OUTPut:AUTO:CURRent:STATe", ruleOn<BY_CURRENT>, ruleOnQ<BY_CURRENT>),
    {"MEASure[:SCALar]:VOLTage[:DC]?", reading<'v', true>, 0},
    {"MEASure[:SCALar]:CURRent[:DC]?", reading<'i', true>, 0},
    {"MEASure[:SCALar]:POWer[:DC]?", reading<'p', true>, 0},
    {"MEASure[:SCALar]:ALL[:DC]?", reading<'a', true>, 0},
    {"MEASure[:SCALar]:TEMPerature?", reading<'t', true>, 0},
    {"MEASure[:SCALar]:INPut?", reading<'n', true>, 0},
    {"MEASure[:SCALar]:CHARge?", reading<'c', true>, 0},
    {"MEASure[:SCALar]:ENERgy?", reading<'e', true>, 0},
    {"FETCh[:SCALar]:VOLTage[:DC]?", reading<'v', false>, 0},
    {"FETCh[:SCALar]:CURRent[:DC]?", reading<'i', false>, 0},
    {"FETCh[:SCALar]:POWer[:DC]?", reading<'p', false>, 0},
    {"FETCh[:SCALar]:ALL[:DC]?", reading<'a', false>, 0},
    PAIR("SEQuence:LIST", steps, stepsQ),
    {"SEQuence:CLEar", clearSteps, 0},
    {"SEQuence:ADD", addStep, 0},
    {"SEQuence:STEP?", stepQ, 0},
    {"SEQuence:COUNt?", countQ, 0},
    PAIR("SEQuence:CCSTop", stopOnCc, stopOnCcQ),
    {"SEQuence:RUN", runSteps, 0},
    {"SEQuence:STOP", stopSteps, 0},
    {"SEQuence:STATe?", sequenceQ, 0},
    PAIR("DISPlay:BRIGhtness", light, lightQ),
    PAIR("SYSTem:BEEPer:STATe", flag<BUZZ>, flagQ<BUZZ>),
    {"SYSTem:LOCal", local, 0},
    {"SYSTem:REMote", remote, 0},
    {"SYSTem:KLOCk?", lockQ, 0},
    {"SYSTem:ERRor[:NEXT]?", common<SCPI_SystemErrorNextQ>, 0},
    {"SYSTem:ERRor:COUNt?", common<SCPI_SystemErrorCountQ>, 0},
    {"SYSTem:VERSion?", common<SCPI_SystemVersionQ>, 0},
    {"*IDN?", identityQ, 0},
    {"*RST", reset, 0},
    {"*SAV", save, 0},
    {"*RCL", recall, 0},
    {"*CLS", common<SCPI_CoreCls>, 0},
    {"*ESE", commonNumber<SCPI_CoreEse>, 0},
    {"*ESE?", common<SCPI_CoreEseQ>, 0},
    {"*ESR?", common<SCPI_CoreEsrQ>, 0},
    {"*SRE", commonNumber<SCPI_CoreSre>, 0},
    {"*SRE?", common<SCPI_CoreSreQ>, 0},
    {"*STB?", common<SCPI_CoreStbQ>, 0},
    {"*OPC", common<SCPI_CoreOpc>, 0},
    {"*OPC?", common<SCPI_CoreOpcQ>, 0},
    {"*TST?", common<SCPI_CoreTstQ>, 0},
    {"*WAI", common<SCPI_CoreWai>, 0},
    SCPI_CMD_LIST_END};

static size_t collect(scpi_t *x, const char *data, size_t n) {
  if (!self(x).idle()) self(x).out.append(data, n);
  return n;
}
static int erred(scpi_t *x, int_fast16_t code) {
  Scpi &q = self(x);
  if (!q.code) q.code = code;  // 0: the last error has been read
  return 0;
}
static scpi_interface_t INTERFACE = {erred, collect, nullptr, nullptr, nullptr};

// run() fills want before it is used.
// cppcheck-suppress uninitMemberVar
Scpi::Scpi(Supply &supply, Control &control, void (*store)(const Control &)) : s(supply), c(control), store(store) {
  SCPI_Init(&ctx, COMMANDS, &INTERFACE, scpi_units_def, "", "", "", "", buffer, sizeof buffer, queue, 8);
  ctx.user_context = this;
}

std::string Scpi::run(const std::string &line) {
  refused = failed = remote = fresh = keep = false;
  code = 0;
  checked = c.seq;
  busy = c.armed || c.step >= 0;
  told = 0;
  out.clear();
  for (int32_t &w : want) w = -1;
  std::string text = line;
  if (strcasecmp(line.c_str(), "OUTP OFF")) c.wake();  // off doesn't wait for the reading that this takes
  else c.usedAt = stamp();
  dry = true;
  refused = !SCPI_Parse(&ctx, &text[0], text.size());
  if (!refused && !c.fits(want)) refused = error(SCPI_ERROR_SETTINGS_CONFLICT, UNFIT) != SCPI_RES_OK;
  dry = false;
  for (int32_t &w : want) w = -1;
  if (refused) {
    c.events.add(EV_REFUSED, code, 0, 0, line.c_str());
    return "";
  }
  text = line;
  SCPI_Parse(&ctx, &text[0], text.size());
  flush();
  if (keep) store(c);
  if (failed) c.events.add(EV_FAILED, code, 0, 0, line.c_str());
  return std::move(out);  // with its memory: a long answer must not hold it until the next one
}

std::string Scpi::errors() {
  std::string all;
  bool r = refused, f = failed;
  while (SCPI_ErrorCount(&ctx) > 0) all += run("SYST:ERR?");
  refused = r;
  failed = f;
  return all;
}
