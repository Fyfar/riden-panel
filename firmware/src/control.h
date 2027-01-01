// Decides when the output is on. The rules:
// - Only change() with ON = 1 switches it on, and only a deliberate press or command calls that. A running sequence, which
//   needed that press to start, may switch it back on after one of its own Off steps: resume(). Nothing else may.
// - Anything unusual switches it off: a restart, a lost link, an unconfirmed change, an update.
// - A change we refuse ourselves changes nothing.
#pragma once
#include "supply.h"

enum { VSET, ISET, OVP, OCP, ON, BOOT, BUZZ, LIGHT, FIELDS };
struct Field { uint16_t reg; int scale; };
extern const Field FIELD[FIELDS];

enum Rule { BY_TIME, BY_CHARGE, BY_CURRENT, RULES };  // minutes, Ah, amps
enum Why : uint8_t { NONE, RULE_TIME, RULE_CHARGE, RULE_CURRENT, FINISHED, RESTARTED, LINK_LOST, UNCONFIRMED, UPDATING, SEQUENCE_CC };

enum End : uint8_t { ONCE, LOOP, STAY_ON };  // what follows the last step: off, the first step again, or the output stays on

const uint8_t MAX_STEPS = 10;
const float STEP_OFF = -1;  // as the voltage of a step: the output is off meanwhile
struct Step {
  float v, i, secs;
  bool off() const { return v < 0; }
};
struct Saved {  // kept in flash
  uint32_t magic = 0x524B3034;
  bool ruleOn[RULES] = {false, false, false};
  float ruleVal[RULES] = {60, 2, 0.1};
  uint8_t steps = 3;
  Step step[MAX_STEPS] = {{5, 1, 10}, {9, 1, 10}, {12, 1, 10}};
  bool scpiPort = false;  // SCPI over TCP has to be allowed first
  bool stopOnCc = false;  // a running sequence ends, output off, when the supply limits the current
  bool stayConnected = false;  // also while nobody uses the board; the supply's keypad stays locked then
};

class Control {
 public:
  explicit Control(Supply &supply) : s(supply) {}
  Saved saved;
  float progress[RULES] = {};  // 0..1
  int8_t step = -1;            // running step, -1 = none
  bool armed = false;          // the sequence is approved and starts with the next switch-on
  End atEnd = ONCE;            // chosen for each run, never stored
  uint32_t runs = 0;           // rises with every approval, so that a log knows which run it belongs to
  bool resting = false;        // the output is off for an Off step of the running sequence
  bool released = false;       // silent, so the supply unlocks its keypad
  bool updating = false;       // the firmware is being replaced: the output must stay off
  Why why = NONE;              // what switched the output off, NONE = the user or the supply itself

  void tick();  // polls the supply and applies every rule; call it all the time
  double maxOf(int field) const;
  // Register values, -1 = leave alone. False means not confirmed, and the output has been told to go off.
  bool change(const int32_t (&want)[FIELDS]);
  void off(Why reason);  // keeps trying until the supply reports the output off
  bool offPending() const { return pendingOff; }
  void setRule(Rule r, bool on, float value);
  // The first step the supply can't do safely, -1 = all fine. cut: the over-voltage cutoff about to be set, if any.
  int badStep(const Saved &q, int32_t cut = -1) const;
  bool fits(const int32_t (&want)[FIELDS]) const;  // false: it would start an approved sequence that is no longer safe
  bool saveMemory(int n);             // stores the settings in use as M1..M9
  bool runSequence(End then);  // with the output off it only arms
  bool going(uint32_t run) const { return run == runs && (armed || step >= 0); }  // that run waits or is under way
  void stopSequence() { armed = resting = false; step = -1; }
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
  double secondsLeft() const { return step < 0 ? 0 : saved.step[step].secs - (millis() - stepAt) / 1000.0; }
  uint32_t secondsOn() const { return s.on() ? (millis() - onSince) / 1000 : 0; }

 private:
  Supply &s;
  bool wasOn = false, pendingOff = false;
  uint32_t resumedAt = 0, onSince = 0, mahSeen = 0, mahUsed = 0, lowSince = 0, stepAt = 0, ccSince = 0;
  bool poll(bool all = false);
  bool applyStep(int n);
  bool rest();         // switches off for an Off step
  bool resume(int n);  // switches back on after it
  bool seenOff();
  bool taken(const int32_t (&want)[FIELDS]);
};
