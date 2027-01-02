// Decides when the output is on. The rules:
// - Only change() with ON = 1 switches it on, and only a deliberate press or command calls that. A running sequence, which
//   needed that press to start, may switch it back on after one of its own Off steps: resume(). Nothing else may.
// - Anything unusual switches it off: a restart, a lost link, an unconfirmed change, an update.
// - A change we refuse ourselves changes nothing.
#pragma once
#include <math.h>
#include "events.h"
#include "supply.h"

enum { VSET, ISET, OVP, OCP, ON, BOOT, BUZZ, LIGHT, FIELDS };
struct Field { uint16_t reg; int scale; };
extern const Field FIELD[FIELDS];

enum Rule { BY_TIME, BY_CHARGE, BY_CURRENT, RULES };  // minutes, Ah, amps
enum Why : uint8_t { NONE, RULE_TIME, RULE_CHARGE, RULE_CURRENT, FINISHED, RESTARTED, LINK_LOST, UNCONFIRMED, UPDATING, SEQUENCE_CC };

enum End : uint8_t { ONCE, LOOP, STAY_ON };  // what follows the last step: off, the first step again, or the output stays on

const uint8_t MAX_STEPS = 30;
enum Kind : uint8_t { HOLD, RAMP, REST };  // RAMP goes to its values within its time. REST: the output is off meanwhile
struct Step {  // V x100, A x1000, as the supply takes them
  uint16_t v, i;
  uint32_t kind : 2, ms : 30;
  static Step of(Kind kind, double v, double i, double secs) { return {uint16_t(lround(v * 100)), uint16_t(lround(i * 1000)), kind, uint32_t(lround(secs * 1000))}; }
  static Step hold(double v, double i, double secs) { return of(HOLD, v, i, secs); }
  static Step ramp(double v, double i, double secs) { return of(RAMP, v, i, secs); }
  static Step rest(double secs) { return of(REST, 0, 0, secs); }
};
static_assert(sizeof(Step) == 8, "they are stored like this, and the page sums them up");
struct Steps {  // kept in flash
  uint32_t magic = 0x53455131;
  uint32_t count = 3;
  Step step[MAX_STEPS] = {{500, 1000, HOLD, 10000}, {900, 1000, HOLD, 10000}, {1200, 1000, HOLD, 10000}};
  uint16_t sum() const { return crc16(reinterpret_cast<const uint8_t *>(step), count * sizeof(Step)); }  // tells a page that they have changed
};
struct Saved {  // kept in flash
  uint32_t magic = 0x524B3035;
  bool ruleOn[RULES] = {false, false, false};
  float ruleVal[RULES] = {60, 2, 0.1};
  bool scpiPort = false;  // SCPI over TCP has to be allowed first
  bool stopOnCc = false;  // a running sequence ends, output off, when the supply limits the current
  bool stayConnected = false;  // also while nobody uses the board; the supply's keypad stays locked then
};

class Control {
 public:
  explicit Control(Supply &supply) : s(supply) {}
  Saved saved;
  Steps seq;
  float progress[RULES] = {};  // 0..1
  int8_t step = -1;            // running step, -1 = none
  bool armed = false;          // the sequence is approved and starts with the next switch-on
  End atEnd = ONCE;            // chosen for each run, never stored
  uint8_t begun = 0;           // rises with every step that begins, so that a log sees a single step repeat
  uint32_t runs = 0;           // rises with every approval, so that a log knows which run it belongs to
  bool resting = false;        // the output is off for an Off step of the running sequence
  bool released = false;       // silent, so the supply unlocks its keypad
  bool updating = false;       // the firmware is being replaced: the output must stay off
  Why why = NONE;              // what switched the output off, NONE = the user or the supply itself

  volatile bool offWaits = false;  // an OUTP OFF waits for its turn, so a long line has to end. Set by the HTTP handlers

  Events events;

  void notice();  // records what has changed about the connection; call it after tick()
  void tick();  // polls the supply and applies every rule; call it all the time
  double maxOf(int field) const;
  // Register values, -1 = leave alone. False means not confirmed, and the output has been told to go off.
  bool change(const int32_t (&want)[FIELDS]);
  void off(Why reason);  // keeps trying until the supply reports the output off
  bool offPending() const { return pendingOff; }
  void setRule(Rule r, bool on, float value);
  // The first step the supply can't do safely, -1 = all fine. cut: the over-voltage cutoff about to be set, if any.
  int badStep(const Steps &q, int32_t cut = -1) const;
  bool fits(const int32_t (&want)[FIELDS]) const;  // false: it would start an approved sequence that is no longer safe
  bool saveMemory(int n);             // stores the settings in use as M1..M9
  bool runSequence(End then);  // with the output off it only arms
  bool going(uint32_t run) const { return run == runs && (armed || step >= 0); }  // that run waits or is under way
  void stopSequence(Why reason = NONE);
  bool ramping() const { return step >= 0 && seq.step[step].kind == RAMP; }
  bool setByRamp(uint16_t v, uint16_t i) const { return glide.any && v == glide.seenV && i == glide.seenI; }
  // The supply locks its keypad while anything talks to it (writing R_LOCK is confirmed but ignored) and unlocks it after
  // 4 to 5 s of silence. Nothing here can act meanwhile, so it is refused while a sequence or auto-off is at work.
  bool canRelease() const;
  bool release(bool on);  // because somebody asked for it: then only somebody can undo it
  // Connects while the board is in use and goes silent 30 s after, so that the keypad is free when nobody needs us. Work under
  // way counts as use. Starts connected, for one look at the supply: an output that is on after a restart has to go off.
  void attend(bool busy);
  void wake();  // connects now, unless somebody has disconnected
  volatile uint32_t usedAt = 0;  // stamp() of the last page, script or work, 0 = none. Also set by the HTTP handlers
  bool byUser = false;           // released because somebody asked for it
  double secondsLeft() const { return step < 0 ? 0 : (seq.step[step].ms - double(millis() - stepAt)) / 1000; }
  uint32_t secondsOn() const { return s.on() ? (millis() - onSince) / 1000 : 0; }

 private:
  Supply &s;
  bool wasOn = false, pendingOff = false;
  uint32_t resumedAt = 0, onSince = 0, mahSeen = 0, mahUsed = 0, lowSince = 0, ccSince = 0;
  uint32_t stepAt = 0;     // when the running step began by the plan
  uint32_t changedAt = 0;  // and when the supply really had its values
  // For the events
  struct Cause { Source by; Why why; uint32_t at; } onBy = {}, offBy = {};  // who asked for it; at: stamp(), 0 = nobody
  bool notedOn = false, notedRun = false, notedSilent = false;  // what the last events said
  bool quiet = false;  // the output is switched for an Off step, which is no event
  uint16_t notedTrip = 0;
  uint32_t notedTroubles = 0, linkAt = 0;
  void note();
  void noteStart();
  void noteEnd(Why reason);
  bool poll(bool all = false);
  bool atLimit() const;  // the measured current is what the limit allows
  struct Glide {  // the ramp under way
    bool any = false;
    uint16_t v = 0, i = 0;          // the values asked for last
    uint16_t seenV = 0, seenI = 0;  // and the last ones that the supply has shown
    uint32_t second = 0;            // of the ramp, when they were asked for
    uint8_t misses = 0;             // readings in a row with other values
  } glide;
  bool send(uint16_t v, uint16_t i);
  void startOf(int n, uint16_t &v, uint16_t &i) const;  // where step n begins
  bool applyStep(int n);                                // the beginning of step n
  void begin(int n, uint32_t at) { step = n, stepAt = at, changedAt = millis(), begun++; }
  void nextStep();
  bool followRamp(uint32_t t, bool &done);
  bool rest();         // switches off for an Off step
  bool resume(int n);  // switches back on after it
  bool seenOff();
  bool taken(const int32_t (&want)[FIELDS]);
};
