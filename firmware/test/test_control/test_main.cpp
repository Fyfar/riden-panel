// The output rules, tested against a simulated supply: pio test -e native
#include "../sim.h"
#include <algorithm>
#include <string>
#include "../../src/history.h"
#include "../../src/saver.h"
#include "../../src/stored.h"
#include "../../src/twice.h"

struct Rig {
  Supply s;
  Control c{s};
  void run(double seconds) {
    for (unsigned long end = now + seconds * 1000; now < end; now += 400) c.tick();
  }
  bool set(int field, double x, int field2 = -1, double x2 = 0) {
    int32_t want[FIELDS];
    for (auto &w : want) w = -1;
    want[field] = x * FIELD[field].scale + .5;
    if (field2 >= 0) want[field2] = x2 * FIELD[field2].scale + .5;
    return c.change(want);
  }
};


void tearDown() {}

#define OFF(reason) TEST_ASSERT_EQUAL(0, reg[R_ON]); TEST_ASSERT_EQUAL(reason, r.c.why)

void crc() {
  const uint8_t q[] = {1, 3, 0, 0, 0, 10};
  TEST_ASSERT_EQUAL_HEX16(0xCDC5, crc16(q, 6));
}
void never_on_by_itself() {
  Rig r;
  for (int k = 0; k < RULES; k++) r.c.setRule(Rule(k), true, 0.1);
  r.run(5);
  TEST_ASSERT_TRUE(r.c.runSequence(LOOP));
  r.set(VSET, 9), r.set(ISET, 2), r.set(BUZZ, 1), r.c.stopSequence();
  r.c.runSequence(LOOP);
  r.run(60);
  dead = true, r.run(20), dead = false, r.run(20);
  TEST_ASSERT_EQUAL(0, onWrites);
  TEST_ASSERT_EQUAL(0, r.c.maxOf(BOOT));
}
void on_and_off() {
  Rig r;
  r.run(1);
  TEST_ASSERT_TRUE(r.set(ON, 1));
  r.run(60);
  TEST_ASSERT_EQUAL(1, reg[R_ON]);
  TEST_ASSERT_TRUE(r.set(ON, 0));
  r.run(1);
  OFF(NONE);
}
void off_is_quick() {
  Rig r;
  r.run(1), r.set(ON, 1), r.run(2);
  asked = offAt = 0;
  TEST_ASSERT_TRUE(r.set(ON, 0));
  TEST_ASSERT_EQUAL(1, offAt);
  TEST_ASSERT_LESS_OR_EQUAL(4, asked);  // two, or four when the settings are due as well
  OFF(NONE);
  r.set(ON, 1);
  TEST_ASSERT_TRUE(r.set(ON, 0, VSET, 7));  // settings in the same line are still read back
  TEST_ASSERT_EQUAL(700, r.s.held(R_VSET));
}
void an_ignored_off_is_not_reported_as_done() {
  Rig r;
  r.run(1), r.set(ON, 1), r.run(2);
  ignoreReg = R_ON;
  TEST_ASSERT_FALSE(r.set(ON, 0));
  TEST_ASSERT_TRUE(r.c.offPending());
  ignoreReg = -1, r.run(1);  // tried again until it works
  OFF(NONE);
  TEST_ASSERT_FALSE(r.c.offPending());
}
void an_off_without_a_reading_after_it_is_not_reported_as_done() {
  Rig r;
  r.run(1), r.set(ON, 1), r.run(2);
  readsFail = true;
  TEST_ASSERT_FALSE(r.set(ON, 0));
  TEST_ASSERT_EQUAL(0, reg[R_ON]);
  TEST_ASSERT_TRUE(r.c.offPending());
  readsFail = false, r.run(1);
  OFF(NONE);
}
void off_then_on_at_once() {
  Rig r;
  r.run(1), r.set(ON, 1), r.c.off(UNCONFIRMED);
  TEST_ASSERT_TRUE(r.set(ON, 1));
  r.run(10);
  TEST_ASSERT_EQUAL(1, reg[R_ON]);
}
void restart_switches_off() {
  reg[R_ON] = 1;
  Rig r;
  r.run(1);
  OFF(RESTARTED);
}
void lost_link_switches_off() {
  Rig r;
  r.run(1), r.set(ON, 1);
  dead = true, r.run(10), dead = false;
  r.run(1);
  OFF(LINK_LOST);
}
void short_dropout_is_tolerated() {
  Rig r;
  r.run(1), r.set(ON, 1), r.run(1);
  dead = true, r.run(2), dead = false;
  r.run(5);
  TEST_ASSERT_EQUAL(1, reg[R_ON]);
}
void off_is_retried_until_seen() {
  Rig r;
  r.run(1), r.set(ON, 1);
  dead = true, r.c.off(NONE), dead = false;
  r.run(1);
  TEST_ASSERT_EQUAL(0, reg[R_ON]);
}
void unconfirmed_change_switches_off() {
  Rig r;
  r.run(1), r.set(ON, 1);
  badReg = R_VSET;
  TEST_ASSERT_FALSE(r.set(VSET, 6));
  OFF(UNCONFIRMED);
}
void switch_on_without_reply_goes_off_again() {
  Rig r;
  r.run(1);
  loseReplies = 3;
  TEST_ASSERT_FALSE(r.set(ON, 1));
  r.run(1);
  OFF(UNCONFIRMED);
}
void on_is_asked_for_only_once() {  // a cutoff may have tripped since, and the reply was lost
  Rig r;
  r.run(1);
  loseReplies = 1;
  TEST_ASSERT_FALSE(r.set(ON, 1));
  TEST_ASSERT_EQUAL(1, onWrites);
  r.run(1);
  OFF(UNCONFIRMED);
  TEST_ASSERT_TRUE(r.set(ON, 1));  // pressed again
  TEST_ASSERT_EQUAL(2, onWrites);
}
void failed_setting_never_reaches_on() {
  Rig r;
  r.run(1);
  badReg = R_VSET;
  TEST_ASSERT_FALSE(r.set(VSET, 6, ON, 1));
  TEST_ASSERT_EQUAL(0, onWrites);
}
void ignored_setting_never_reaches_on() {
  Rig r;
  reg[R_VSET] = 700;  // not what the first step asks for
  r.run(1);
  ignoreReg = R_VSET;
  TEST_ASSERT_FALSE(r.set(VSET, 6, ON, 1));
  TEST_ASSERT_TRUE(r.c.runSequence(ONCE));
  TEST_ASSERT_FALSE(r.set(ON, 1));
  ignoreReg = R_OVP;
  TEST_ASSERT_FALSE(r.set(OVP, 20, ON, 1));
  TEST_ASSERT_EQUAL(0, onWrites);
}
void ignored_live_change_switches_off() {
  Rig r;
  r.run(1), r.set(ON, 1);
  ignoreReg = R_VSET;
  TEST_ASSERT_FALSE(r.set(VSET, 6));
  OFF(UNCONFIRMED);
  setUp();
  Rig q;
  q.run(1), q.set(ON, 1), q.c.runSequence(ONCE);
  ignoreReg = R_VSET, q.run(12);
  TEST_ASSERT_EQUAL(0, reg[R_ON]);
}
void auto_off_by_time() {
  Rig r;
  r.run(1), r.c.setRule(BY_TIME, true, 1), r.set(ON, 1);
  r.run(50);
  TEST_ASSERT_EQUAL(1, reg[R_ON]);
  r.run(15);
  OFF(RULE_TIME);
}
void auto_off_by_charge() {
  Rig r;
  reg[R_MAH + 1] = 700;
  r.run(1), r.c.setRule(BY_CHARGE, true, 0.5), r.set(ON, 1);
  reg[R_MAH + 1] = 1100, r.run(5);
  TEST_ASSERT_EQUAL(1, reg[R_ON]);
  reg[R_MAH + 1] = 1200, r.run(2);
  OFF(RULE_CHARGE);
}
void auto_off_by_low_current() {
  Rig r;
  for (int ms = 0; ms < 2; ms++) {  // odd and even start times
    setUp(), now += ms;
    Rig q;
    q.run(1), q.c.setRule(BY_CURRENT, true, 0.1), q.set(ON, 1), reg[R_I] = 50, q.run(5);
    TEST_ASSERT_TRUE(q.s.online());
    TEST_ASSERT_EQUAL(1, reg[R_ON]);
  }
  setUp();
  r.run(1), r.c.setRule(BY_CURRENT, true, 0.1), r.set(ON, 1);
  reg[R_I] = 50, r.run(8), reg[R_I] = 500, r.run(3), reg[R_I] = 50, r.run(8);
  TEST_ASSERT_EQUAL(1, reg[R_ON]);
  r.run(5);
  OFF(RULE_CURRENT);
}
void sequence_waits_for_the_button_then_runs() {
  Rig r;
  r.run(1), r.c.runSequence(ONCE), r.run(30);
  TEST_ASSERT_EQUAL(0, reg[R_ON]);
  TEST_ASSERT_TRUE(r.c.armed);
  TEST_ASSERT_TRUE(r.set(ON, 1));
  TEST_ASSERT_EQUAL(0, r.c.step);
  r.run(12);
  TEST_ASSERT_EQUAL(900, reg[R_VSET]);
  r.run(25);
  OFF(FINISHED);
  TEST_ASSERT_EQUAL(1, onWrites);
}
void sequence_repeats_until_stopped() {
  Rig r;
  r.run(1), r.set(ON, 1), r.c.runSequence(LOOP), r.run(100);
  TEST_ASSERT_TRUE(r.c.step >= 0);
  r.set(VSET, 7), r.run(30);
  TEST_ASSERT_EQUAL(-1, r.c.step);
  TEST_ASSERT_EQUAL(700, reg[R_VSET]);
}
void sequence_can_keep_the_output_on() {
  Rig r;
  r.run(1), r.c.runSequence(STAY_ON), r.run(5);
  TEST_ASSERT_EQUAL(0, onWrites);
  r.set(ON, 1), r.run(60);
  TEST_ASSERT_EQUAL(1, reg[R_ON]);
  TEST_ASSERT_EQUAL(1200, reg[R_VSET]);
  TEST_ASSERT_TRUE(r.c.step == -1 && !r.c.armed && !r.c.offPending());
  TEST_ASSERT_EQUAL(1, onWrites);
}
void sequence_that_keeps_on_stays_off_after_an_off_step() {
  Rig r;
  r.c.seq.count = 2, r.c.seq.step[1].kind = REST;
  r.run(1), r.c.runSequence(STAY_ON), r.set(ON, 1), r.run(60);
  OFF(FINISHED);
  TEST_ASSERT_EQUAL(-1, r.c.step);
  TEST_ASSERT_EQUAL(1, onWrites);
}
void auto_off_works_after_a_sequence_that_keeps_on() {
  Rig r;
  r.c.setRule(BY_TIME, true, 1);
  r.run(1), r.c.runSequence(STAY_ON), r.set(ON, 1), r.run(50);
  TEST_ASSERT_TRUE(reg[R_ON] && r.c.step == -1);
  TEST_ASSERT_FALSE(r.c.release(true));  // so it stays connected
  r.run(12);  // a minute since the switch-on, not since the end
  OFF(RULE_TIME);
  setUp();
  Rig q;
  q.run(1), q.c.runSequence(STAY_ON), q.set(ON, 1), q.run(15);
  badReg = R_VSET, q.run(15);
  TEST_ASSERT_EQUAL(0, reg[R_ON]);
  TEST_ASSERT_EQUAL(UNCONFIRMED, q.c.why);
}
void sequence_failing_step_switches_off() {
  Rig r;
  r.run(1), r.set(ON, 1), r.c.runSequence(ONCE);
  badReg = R_VSET, r.run(12);
  OFF(UNCONFIRMED);
}
void sequence_unsafe_after_approval_is_refused() {
  Rig r;
  r.run(1), r.c.runSequence(ONCE), r.set(OVP, 10);
  TEST_ASSERT_EQUAL(2, r.c.badStep(r.c.seq));
  TEST_ASSERT_FALSE(r.set(ON, 1));
  TEST_ASSERT_EQUAL(0, onWrites);
  TEST_ASSERT_TRUE(r.c.armed);
}
static void offInTheMiddle(Rig &r, End end) {
  r.c.seq.step[1].kind = REST;  // 5 V, off, 12 V, each for 10 s
  r.run(1), r.c.runSequence(end), r.set(ON, 1), r.run(13);
  TEST_ASSERT_EQUAL(0, reg[R_ON]);
  TEST_ASSERT_TRUE(r.c.resting);
  TEST_ASSERT_EQUAL(1, r.c.step);
}
void off_step_switches_off_and_back_on() {
  Rig r;
  offInTheMiddle(r, ONCE);
  TEST_ASSERT_FALSE(r.c.release(true));
  r.run(10);
  TEST_ASSERT_EQUAL(1, reg[R_ON]);
  TEST_ASSERT_EQUAL(1200, reg[R_VSET]);
  TEST_ASSERT_EQUAL(2, r.c.step);
  r.run(12);
  OFF(FINISHED);
  r.run(60);
  TEST_ASSERT_EQUAL(2, onWrites);
}
void off_step_last_and_repeated() {
  Rig r;
  r.c.seq.count = 2, r.c.seq.step[1].kind = REST;
  r.run(1), r.c.runSequence(LOOP), r.set(ON, 1), r.run(90);
  TEST_ASSERT_TRUE(r.c.step >= 0);
  TEST_ASSERT_GREATER_THAN(3, onWrites);
}
void nothing_comes_back_on_after_an_off_step_that_was_ended() {
  for (int how = 0; how < 8; how++) {
    setUp();
    Rig r;
    offInTheMiddle(r, LOOP);
    if (how == 0) r.set(ON, 0);
    if (how == 1) r.c.stopSequence();
    if (how == 2) r.set(VSET, 7);
    if (how == 3) dead = true, r.run(8), dead = false;
    if (how == 4) reg[R_PROTECT] = 1;
    if (how == 5) r.set(OVP, 10);  // the 12 V step no longer fits
    if (how == 6) badReg = R_VSET;
    if (how == 7) r.c.off(UPDATING);
    r.run(60);
    TEST_ASSERT_EQUAL_MESSAGE(1, onWrites, std::to_string(how).c_str());
    TEST_ASSERT_EQUAL(0, reg[R_ON]);
    TEST_ASSERT_EQUAL(-1, r.c.step);
    if (how == 3) TEST_ASSERT_EQUAL(LINK_LOST, r.c.why);
  }
}
void switching_on_in_an_off_step_ends_the_sequence() {
  Rig r;
  offInTheMiddle(r, LOOP);
  TEST_ASSERT_TRUE(r.set(ON, 1));
  r.run(60);
  TEST_ASSERT_EQUAL(1, reg[R_ON]);
  TEST_ASSERT_EQUAL(500, reg[R_VSET]);
  TEST_ASSERT_EQUAL(-1, r.c.step);
}
void off_step_that_does_not_go_off_ends_the_sequence() {
  Rig r;
  r.c.seq.step[1].kind = REST;
  r.run(1), r.c.runSequence(LOOP), r.set(ON, 1);
  ignoreReg = R_ON, r.run(15);
  TEST_ASSERT_EQUAL(-1, r.c.step);
  ignoreReg = -1, r.run(30);
  OFF(UNCONFIRMED);
}
void off_step_keeps_auto_off_counting() {
  Rig r;
  r.c.setRule(BY_TIME, true, 1);
  offInTheMiddle(r, LOOP), r.run(60);
  OFF(RULE_TIME);
  int before = onWrites;
  r.run(60);
  TEST_ASSERT_EQUAL(before, onWrites);
  setUp();
  Rig q;
  q.c.setRule(BY_CHARGE, true, 0.5), q.c.setRule(BY_CURRENT, true, 0.1);
  q.c.seq.step[1].ms = 20000;
  reg[R_MAH + 1] = 700;
  offInTheMiddle(q, ONCE);
  reg[R_I] = 0, q.run(12);  // no current in an Off step is no reason to stop
  TEST_ASSERT_TRUE(q.c.resting);
  reg[R_I] = 500, q.run(8);
  TEST_ASSERT_EQUAL(1, reg[R_ON]);
  reg[R_MAH + 1] = 300, q.run(1);  // the supply restarted its counter
  TEST_ASSERT_EQUAL(1, reg[R_ON]);
  reg[R_MAH + 1] = 500, q.run(1);
  TEST_ASSERT_EQUAL(0, reg[R_ON]);
  TEST_ASSERT_EQUAL(RULE_CHARGE, q.c.why);
}
void cc_needs_the_current_at_the_limit() {
  Rig r;
  r.run(1), r.set(ON, 1);
  const auto cc = [&](uint16_t limit, uint16_t i) {
    reg[R_ISET] = limit, reg[R_I] = i, reg[R_CC] = 1, r.run(1);
    return int(r.s.regs[R_CC]);
  };
  TEST_ASSERT_EQUAL(0, cc(100, 0));  // rising voltage, 0 V, near the input voltage
  TEST_ASSERT_EQUAL(1, cc(500, 495));
  TEST_ASSERT_EQUAL(0, cc(500, 400));
  TEST_ASSERT_EQUAL(1, cc(5, 0));  // at 5 mA or less the supply's word is taken
  TEST_ASSERT_EQUAL(0, cc(6, 0));
  reg[R_CC] = 0, reg[R_ISET] = 5, r.run(1);
  TEST_ASSERT_EQUAL(0, r.s.regs[R_CC]);
}
void cc_of_an_earlier_run_is_forgotten() {
  Rig r;
  r.run(1), r.c.runSequence(LOOP), r.set(ON, 1);
  reg[R_I] = 1000, reg[R_CC] = 1, r.run(3), r.set(ON, 0), r.run(5);
  reg[R_CC] = 0, r.c.saved.stopOnCc = true;
  r.c.runSequence(LOOP), r.set(ON, 1);
  reg[R_CC] = 1, r.run(.4), reg[R_CC] = 0, r.run(3);  // charging what is connected
  TEST_ASSERT_EQUAL(1, reg[R_ON]);
}
void sequence_stops_on_cc_only_if_asked() {
  Rig r;
  reg[R_I] = 1000;  // at the limit of every step
  r.run(1), reg[R_CC] = 1, r.c.runSequence(LOOP), r.set(ON, 1), r.run(60);
  TEST_ASSERT_TRUE(r.c.step >= 0);
  r.c.saved.stopOnCc = true, r.run(3);  // also while it runs, once the step has settled
  OFF(SEQUENCE_CC);
  TEST_ASSERT_EQUAL(-1, r.c.step);
  r.run(60);
  TEST_ASSERT_EQUAL(1, onWrites);
  r.set(ON, 1), r.run(60);  // without a sequence CC is normal
  TEST_ASSERT_EQUAL(1, reg[R_ON]);
  setUp();
  Rig q;
  reg[R_I] = 1000;
  q.c.saved.stopOnCc = true;
  offInTheMiddle(q, ONCE);
  reg[R_CC] = 1, q.run(5);  // means nothing while the output is off
  TEST_ASSERT_TRUE(q.c.resting);
  reg[R_CC] = 0, q.run(6);
  TEST_ASSERT_EQUAL(2, q.c.step);
  reg[R_CC] = 1, q.run(1);
  TEST_ASSERT_EQUAL(0, reg[R_ON]);
}
void sequence_stop_on_cc_lets_a_step_settle() {
  Rig r;
  reg[R_I] = 1000;
  r.c.saved.stopOnCc = true;
  r.run(1), r.c.runSequence(LOOP), r.set(ON, 1);
  reg[R_CC] = 1, r.run(0.8), reg[R_CC] = 0, r.run(4);
  TEST_ASSERT_EQUAL(0, r.c.step);
  reg[R_CC] = 1, r.run(0.4);  // later the first reading counts
  OFF(SEQUENCE_CC);
  setUp();
  Rig q;
  q.c.saved.stopOnCc = true;
  for (Step &x : q.c.seq.step) x.ms = 1000;
  q.run(1), q.c.runSequence(LOOP), q.set(ON, 1);
  reg[R_I] = 500, reg[R_CC] = 1, q.run(6);  // at half the limit: the voltage only rises all the time
  TEST_ASSERT_TRUE(q.c.step >= 0);
  reg[R_I] = 996, q.run(3);
  TEST_ASSERT_EQUAL(SEQUENCE_CC, q.c.why);
}
// An RD6012, whose current registers count in 10 mA.
static void rd6012() { reg[R_ID] = 60121, reg[R_ISET] = 100, reg[R_OCP] = 300, reg[R_I] = 50; }
void ramp_in_steps_of_10_mA() {
  rd6012();
  Rig r;
  r.run(1);
  r.c.seq.count = 2, r.c.seq.step[0] = Step::hold(5, 1, 2), r.c.seq.step[1] = Step::ramp(9, 2.37, 20);
  TEST_ASSERT_TRUE(r.c.runSequence(STAY_ON) && r.set(ON, 1));
  r.run(40);
  TEST_ASSERT_EQUAL(1, reg[R_ON]);
  TEST_ASSERT_EQUAL(237, reg[R_ISET]);
  TEST_ASSERT_EQUAL(900, reg[R_VSET]);
  r.c.seq.step[0].i = 5;  // made for a supply with 1 mA
  TEST_ASSERT_EQUAL(0, r.c.badStep(r.c.seq));
  r.c.seq.step[0].i = 12200;
  TEST_ASSERT_EQUAL(0, r.c.badStep(r.c.seq));
}
void cc_in_steps_of_10_mA() {
  rd6012();
  Rig r;
  r.run(1), r.set(ON, 1), reg[R_CC] = 1;
  const int is[][3] = {{100, 96, 1}, {100, 94, 0}, {1000, 981, 1}, {1000, 979, 0}, {5, 0, 1}, {6, 0, 0}};
  for (auto &x : is) {
    reg[R_ISET] = x[0], reg[R_I] = x[1], r.run(1);
    TEST_ASSERT_EQUAL(x[2], r.s.regs[R_CC]);
  }
}
void an_unknown_supply_is_only_switched_off() {
  reg[R_ID] = 60126, reg[R_ON] = 1;
  Rig r;
  r.run(2);
  OFF(RESTARTED);
  uint16_t before[128];
  memcpy(before, reg, sizeof reg);
  TEST_ASSERT_FALSE(r.set(ON, 1));
  TEST_ASSERT_FALSE(r.set(VSET, 9));
  TEST_ASSERT_FALSE(r.c.saveMemory(3));
  r.c.runSequence(LOOP), r.set(ON, 1);
  TEST_ASSERT_EQUAL(0, onWrites);
  TEST_ASSERT_EQUAL_MEMORY(before, reg, sizeof reg);
}
void another_model_at_a_new_address() {
  Rig r;
  r.run(1);
  TEST_ASSERT_EQUAL(3000, r.s.prot[1]);
  rd6012(), simAddress = r.s.address = 7, readsFail = false;
  TEST_ASSERT_TRUE(r.s.poll());  // with its cutoffs, though it is not their turn
  TEST_ASSERT_EQUAL(3000, r.s.prot[1]);
  TEST_ASSERT_EQUAL(1000, r.s.regs[R_ISET]);
  TEST_ASSERT_EQUAL_FLOAT(12.1, r.c.maxOf(ISET));
}
void voltage_limits() {
  Rig r;
  r.run(1);
  TEST_ASSERT_EQUAL_FLOAT(19.03, r.s.maxVolts());
  TEST_ASSERT_EQUAL_FLOAT(20.08, r.c.maxOf(VSET));
  TEST_ASSERT_EQUAL_FLOAT(60, maxVoltsFor(70));
  TEST_ASSERT_EQUAL_FLOAT(0, maxVoltsFor(0));
}
void released_keypad() {
  Rig r;
  r.run(1), r.set(ON, 1), r.run(2);
  TEST_ASSERT_TRUE(r.c.release(true));
  unsigned long t = now;
  r.c.tick();
  TEST_ASSERT_EQUAL(t, now);  // silent
  now += 60000, reg[R_VSET] = 700;
  r.c.release(false), r.run(5);
  TEST_ASSERT_EQUAL(1, reg[R_ON]);
  TEST_ASSERT_EQUAL(700, r.s.regs[R_VSET]);
  TEST_ASSERT_TRUE(r.c.secondsOn() < 10);
  r.c.release(true), now += 60000, dead = true, r.c.release(false), r.run(10), dead = false, r.run(1);
  OFF(LINK_LOST);  // a real dropout still counts
}
void release_refused_while_guarding() {
  Rig r;
  r.run(1), r.c.runSequence(ONCE);
  TEST_ASSERT_FALSE(r.c.release(true));
  r.c.stopSequence(), r.c.setRule(BY_TIME, true, 1), r.set(ON, 1);
  TEST_ASSERT_FALSE(r.c.release(true));
  r.set(ON, 0);
  TEST_ASSERT_TRUE(r.c.release(true));
}
void keypad_switch_on_does_not_start_a_sequence() {
  Rig r;
  r.run(1), r.c.runSequence(ONCE);
  reg[R_ON] = 1, r.run(20);
  TEST_ASSERT_EQUAL(-1, r.c.step);
  TEST_ASSERT_EQUAL(500, reg[R_VSET]);
}
// The main loop: attend(), then the rules. page: somebody uses the board all the time.
struct Used : Rig {
  bool page = false, busy = false;
  void go(double seconds) {
    for (unsigned long end = now + seconds * 1000; now < end; now += 400) {
      if (page) c.usedAt = stamp();
      c.attend(busy);
      c.tick();
    }
  }
};
#define SILENT(seconds) { int before_ = asked; r.go(seconds); TEST_ASSERT_EQUAL(before_, asked); TEST_ASSERT_TRUE(r.c.released); }
void silent_after_one_look_when_nobody_is_there() {
  Used r;
  r.go(2);
  TEST_ASSERT_LESS_OR_EQUAL(4, asked);
  SILENT(3600);
  reg[R_ON] = 1, reg[R_VSET] = 900;  // by the keypad
  SILENT(60);
  r.page = true, r.go(2);
  TEST_ASSERT_FALSE(r.c.released);
  TEST_ASSERT_TRUE(r.s.on() && r.s.regs[R_VSET] == 900);
  TEST_ASSERT_EQUAL(1, reg[R_ON]);
  TEST_ASSERT_EQUAL(0, onWrites);
}
void on_after_a_restart_goes_off_before_the_silence() {
  Used r;
  reg[R_ON] = 1, ignoreReg = R_ON;
  r.go(120);
  TEST_ASSERT_TRUE(!r.c.released && r.c.offPending());  // keeps trying
  ignoreReg = -1, r.go(2);
  OFF(RESTARTED);
  r.go(35);
  SILENT(60);
  Used q;
  dead = true, q.go(120);
  TEST_ASSERT_FALSE(q.c.released);  // it can't tell yet
  reg[R_ON] = 1, dead = false, q.go(2);
  TEST_ASSERT_EQUAL(0, reg[R_ON]);
}
void connected_from_the_start_with_a_page_open() {
  Used r;
  r.page = true, r.go(300);
  TEST_ASSERT_FALSE(r.c.released);
}
void silent_half_a_minute_after_the_page() {
  Used r;
  r.page = true, r.go(5), r.set(ON, 1), r.go(5);
  r.page = false, r.go(25);
  TEST_ASSERT_FALSE(r.c.released);
  r.page = true, r.go(1), r.page = false, r.go(25);  // looked in again
  TEST_ASSERT_FALSE(r.c.released);
  r.go(8);
  SILENT(3600);
  TEST_ASSERT_EQUAL(1, reg[R_ON]);  // stays as it is
}
void work_under_way_keeps_the_connection() {
  Used r;
  r.page = true, r.go(2);
  r.c.seq.count = 3, r.c.seq.step[0] = Step::hold(5, 1, 60), r.c.seq.step[1] = Step::rest(60), r.c.seq.step[2] = Step::hold(6, 1, 60);
  r.c.runSequence(ONCE), r.page = false;
  r.go(300);
  TEST_ASSERT_TRUE(!r.c.released && r.c.armed);
  r.set(ON, 1), r.go(90);
  TEST_ASSERT_TRUE(!r.c.released && r.c.resting);
  r.go(60);
  TEST_ASSERT_EQUAL(2, r.c.step);
  r.go(40);
  OFF(FINISHED);
  TEST_ASSERT_FALSE(r.c.released);
  r.go(30);
  SILENT(60);

  Used q;  // auto-off
  q.page = true, q.go(2), q.c.setRule(BY_TIME, true, 5), q.set(ON, 1), q.page = false, q.go(290);
  TEST_ASSERT_FALSE(q.c.released);
  q.go(20);
  TEST_ASSERT_EQUAL(0, reg[R_ON]);
  q.go(30);
  TEST_ASSERT_TRUE(q.c.released);

  Used l;  // a log or an update
  l.busy = true, l.go(600);
  TEST_ASSERT_FALSE(l.c.released);
  l.busy = false, l.go(25);
  TEST_ASSERT_FALSE(l.c.released);
  l.go(10);
  TEST_ASSERT_TRUE(l.c.released);
  l.busy = true, l.go(1);
  TEST_ASSERT_FALSE(l.c.released);

  Used e;  // a repeated sequence never ends
  e.page = true, e.go(2), e.c.seq.count = 1, e.c.seq.step[0] = Step::hold(5, 1, 10), e.c.runSequence(LOOP), e.set(ON, 1), e.page = false, e.go(3600);
  TEST_ASSERT_TRUE(!e.c.released && e.c.step == 0);
}
void disconnected_by_hand_stays_so() {
  Used r;
  r.page = true, r.go(2);
  TEST_ASSERT_TRUE(r.c.release(true));
  SILENT(600);
  r.c.wake();
  SILENT(1);
  r.c.saved.stayConnected = true;
  SILENT(60);
  r.c.release(false), r.go(1);
  TEST_ASSERT_FALSE(r.c.released);
}
void stays_connected_if_chosen() {
  Used r;
  r.c.saved.stayConnected = true;
  r.go(3600);
  TEST_ASSERT_FALSE(r.c.released);
  r.c.saved.stayConnected = false, r.go(2);
  SILENT(10);
  r.c.saved.stayConnected = true, r.go(1);
  TEST_ASSERT_FALSE(r.c.released);
}
void a_silent_supply_is_not_left_alone() {
  Used r;
  r.page = true, r.go(2), r.set(ON, 1), r.go(2), r.page = false;
  dead = true, r.go(120);
  TEST_ASSERT_FALSE(r.c.released);
  dead = false, r.go(2);
  OFF(LINK_LOST);
}

void another_address() {
  Rig r;
  r.run(1), r.set(ON, 1), r.run(1);
  uint32_t t = now;
  int on = onWrites;
  TEST_ASSERT_FALSE(r.s.answers(7));
  TEST_ASSERT_LESS_THAN(1500, now - t);  // far below a lost link
  TEST_ASSERT_EQUAL(1, r.s.address);
  r.run(5);
  TEST_ASSERT_EQUAL(1, reg[R_ON]);
  simAddress = 7, r.run(20);  // changed in the supply's menu
  TEST_ASSERT_TRUE(!r.s.online() && reg[R_ON] == 1);
  TEST_ASSERT_TRUE(r.s.answers(7) && reg[R_ON] == 1);
  r.s.address = 7, r.run(1);
  OFF(LINK_LOST);
  TEST_ASSERT_TRUE(r.s.online() && r.set(VSET, 9));
  TEST_ASSERT_EQUAL(900, reg[R_VSET]);
  TEST_ASSERT_EQUAL(on, onWrites);
}

static struct Kept { Saved saved; Steps steps; } inFlash;
static int saves;
static bool save(const Control &c) {
  const Kept k = {c.saved, c.seq};
  if (!memcmp(&k, &inFlash, sizeof k)) return false;
  inFlash = k;
  return ++saves;
}
void settings_are_saved_once_a_minute() {
  Saver q(save);
  Rig r;
  Saved &s = r.c.saved;
  saves = 0, inFlash = {r.c.saved, r.c.seq};
  q.store(r.c), now += 5000, q.tick();  // nothing new
  TEST_ASSERT_EQUAL(0, saves);
  s.ruleVal[BY_TIME] = 1000, q.store(r.c), now += 2000, q.tick();
  s.ruleVal[BY_TIME] = 1001, q.store(r.c), now += 2000, q.tick();
  TEST_ASSERT_EQUAL(0, saves);  // more may follow
  now += 1000, q.tick();
  TEST_ASSERT_EQUAL(1, saves);
  saves = 0;
  now = 0u - 300000;  // millis() starts again halfway
  for (int k = 1; k <= 600; k++, now = uint32_t(now + 1000)) {
    s.ruleVal[BY_TIME] = k;
    q.store(r.c), q.tick();
  }
  TEST_ASSERT_TRUE(saves >= 9 && saves <= 11);  // changes that never pause are saved too
  now += 60000, q.tick();
  TEST_ASSERT_LESS_OR_EQUAL(11, saves);
  TEST_ASSERT_EQUAL_FLOAT(600, inFlash.saved.ruleVal[BY_TIME]);
  s.ruleVal[BY_TIME] = 7, r.c.seq.count = 1, q.store(r.c);
  TEST_ASSERT_EQUAL_FLOAT(600, inFlash.saved.ruleVal[BY_TIME]);
  q.flush();  // a restart is coming
  TEST_ASSERT_EQUAL_FLOAT(7, inFlash.saved.ruleVal[BY_TIME]);
  TEST_ASSERT_EQUAL(1, inFlash.steps.count);
}

static uint8_t eeprom[1024];
static std::string eepromWrites;
static void boot(Control &c) {
  loadStored([](int at, auto &x) { memcpy(static_cast<void *>(&x), eeprom + at, sizeof x); },
             [](int at, const auto &x) { memcpy(eeprom + at, &x, sizeof x), eepromWrites += std::to_string(at) + " "; }, c.saved, c.seq);
}
void steps_of_older_versions_are_kept() {
  for (uint32_t version : {0x524B3031, 0x524B3032, 0x524B3033, 0x524B3034}) {
    OldSaved old;
    memset(static_cast<void *>(&old), 0, sizeof old);
    old.magic = version, old.ruleOn[BY_CHARGE] = true, old.ruleVal[BY_TIME] = 60, old.ruleVal[BY_CHARGE] = 1.5, old.ruleVal[BY_CURRENT] = .1;
    old.scpiPort = old.stopOnCc = old.stayConnected = true;
    old.steps = 7;
    for (int k = 0; k < 7; k++) old.step[k] = {k == 3 ? -1 : 3.3f + k, 0.057f, 10.f + k};
    memset(eeprom, 0xFF, sizeof eeprom), memcpy(eeprom, &old, sizeof old), eepromWrites.clear();
    Rig a;
    boot(a.c);
    TEST_ASSERT_EQUAL_STRING("688 ", eepromWrites.c_str());  // the steps, before anything else
    TEST_ASSERT_EQUAL(version > 0x524B3031, a.c.saved.scpiPort);
    TEST_ASSERT_EQUAL(version > 0x524B3032, a.c.saved.stopOnCc);
    TEST_ASSERT_EQUAL(version > 0x524B3033, a.c.saved.stayConnected);
    a.c.saved.ruleVal[BY_TIME] = 5;  // another setting is changed and the board restarted
    memcpy(eeprom + SAVED_AT, &a.c.saved, sizeof a.c.saved);
    Rig b;
    boot(b.c);
    TEST_ASSERT_EQUAL_STRING("688 ", eepromWrites.c_str());
    TEST_ASSERT_TRUE(b.c.saved.ruleOn[BY_CHARGE] && b.c.saved.ruleVal[BY_TIME] == 5 && b.c.saved.ruleVal[BY_CHARGE] == 1.5f);
    TEST_ASSERT_EQUAL(7, b.c.seq.count);
    for (int k = 0; k < 7; k++) {
      Step want = k == 3 ? Step::rest(13) : Step::hold(3.3 + k, 0.057, 10 + k);
      TEST_ASSERT_EQUAL_MEMORY(&want, &b.c.seq.step[k], sizeof want);
    }
  }
}
void no_steps_are_kept_too_and_rubbish_is_not() {
  Rig a;
  a.c.seq.count = 0;
  memset(eeprom, 0xFF, sizeof eeprom);
  memcpy(eeprom + SAVED_AT, &a.c.saved, sizeof a.c.saved), memcpy(eeprom + STEPS_AT, &a.c.seq, sizeof a.c.seq);
  Rig b;
  boot(b.c);
  TEST_ASSERT_EQUAL(0, b.c.seq.count);
  for (int how = 0; how < 3; how++) {
    Steps bad;
    if (how == 0) bad.count = 31;
    if (how == 1) bad.step[0].kind = REST;
    if (how == 2) bad.step[2].kind = 3;
    memcpy(eeprom + STEPS_AT, &bad, sizeof bad);
    Rig q;
    boot(q.c);
    TEST_ASSERT_TRUE(q.c.seq.count == 3 && q.c.seq.step[2].v == 1200 && q.c.seq.step[2].kind == HOLD);
  }
  memset(eeprom, 0xFF, sizeof eeprom);
  Rig fresh;
  boot(fresh.c);
  TEST_ASSERT_EQUAL(3, fresh.c.seq.count);
}

// The settings after a restart, as one number that the tests put at both ends.
static int restarted(Twice &t) {
  t.begin();
  TEST_ASSERT_EQUAL(t.data[0], t.data[Twice::ROOM - 1]);  // never half of one and half of the other
  return t.data[0];
}
static bool keep(Twice &t, int what) {
  memset(t.data, what, Twice::ROOM);
  return t.save();
}
void settings_survive_a_power_cut() {
  flashFrom = SETTINGS_AT[0], flashTo = SETTINGS_AT[1] + 4096;
  const auto at = [](int k) { return flashBytes + (SETTINGS_AT[k] - LOG_AT); };
  memset(at(1), 7, 936);  // version 0.4.0 has written this, without a tail
  Twice t;
  t.begin();
  TEST_ASSERT_TRUE(t.data[0] == 7 && t.data[935] == 7);
  for (int k = 10; k < 14; k++) {  // both copies in turn, the older version's first
    static uint8_t before[2 * 4096], after[2 * 4096];
    memcpy(before, at(0), sizeof before);
    TEST_ASSERT_TRUE(keep(t, k));
    memcpy(after, at(0), sizeof after);
    const int n = memcmp(before, after, 4096) ? 0 : 1;
    TEST_ASSERT_EQUAL_MEMORY(before + 4096 * !n, after + 4096 * !n, 4096);  // the newest copy is not touched
    for (uint32_t done = 0; done <= Twice::SIZE; done++) {  // erased, and so many bytes written
      memset(at(n), 0xFF, 4096), memcpy(at(n), after + 4096 * n, done);
      Twice q;
      if (k > 10) {
        const int now = restarted(q);
        TEST_ASSERT_TRUE(now == (done == Twice::SIZE ? k : k - 1) || (done > Twice::ROOM && now == k));
      } else q.begin(), TEST_ASSERT_EQUAL(done == Twice::SIZE ? k : 7, q.data[0]);
    }
    for (int left = 0; left < 4096; left += 64) {  // an erase that stopped halfway
      memcpy(at(0), before, sizeof before), memset(at(n), 0xFF, left);
      Twice q;
      q.begin();
      TEST_ASSERT_EQUAL(k > 10 ? k - 1 : 7, q.data[0]);
    }
    memcpy(at(0), after, sizeof after);
  }
  TEST_ASSERT_EQUAL(13, restarted(t));
  TEST_ASSERT_FALSE(flashOutside);
  flashBad = [](uint32_t) { return true; };  // worn out: the copy from before stays
  TEST_ASSERT_FALSE(keep(t, 14));
  TEST_ASSERT_EQUAL(13, restarted(t));
}
void settings_of_version_0_4_0_are_taken_over() {
  flashFrom = SETTINGS_AT[0], flashTo = SETTINGS_AT[1] + 4096;
  Rig a;
  a.c.saved.ruleVal[BY_TIME] = 42, a.c.seq.count = 2;
  memcpy(flashBytes + (SETTINGS_AT[1] - LOG_AT) + SAVED_AT, &a.c.saved, sizeof a.c.saved);
  memcpy(flashBytes + (SETTINGS_AT[1] - LOG_AT) + STEPS_AT, &a.c.seq, sizeof a.c.seq);
  for (int round = 0; round < 3; round++) {
    Twice t;
    t.begin();
    memcpy(eeprom, t.data, sizeof eeprom);
    Rig b;
    boot(b.c);
    TEST_ASSERT_TRUE(b.c.saved.ruleVal[BY_TIME] == 42 && b.c.seq.count == 2);
    t.data[300] = round, t.save();  // something else is changed
  }
}

static void steps(Rig &r, std::initializer_list<Step> all) {
  r.c.seq.count = 0;
  for (const Step &q : all) r.c.seq.step[r.c.seq.count++] = q;
}
void the_page_has_the_same_checksum() {  // the same steps and numbers as in steps.test.ts
  Rig r;
  steps(r, {});
  TEST_ASSERT_EQUAL(65535, r.c.seq.sum());
  steps(r, {Step::hold(5, 1, 10), Step::ramp(12.34, .057, 86400), Step::rest(1.5)});
  TEST_ASSERT_EQUAL(49748, r.c.seq.sum());
}
void a_long_sequence_keeps_to_its_time() {
  for (Kind kind : {HOLD, RAMP, REST}) {
    setUp();
    Rig r;
    r.c.seq.count = 30;
    for (int k = 0; k < 30; k++) r.c.seq.step[k] = k % 2 ? Step::of(kind, 6, 1, 10) : Step::hold(5, 1, 10);
    r.run(1), r.c.runSequence(ONCE), r.set(ON, 1);
    const unsigned long began = now;
    while (r.c.step >= 0) r.run(.4);
    TEST_ASSERT_INT_WITHIN(3000, 300000, now - began);
    OFF(FINISHED);
  }
  setUp();
  Rig q;  // too short to make up for the changes: each step still gets its time
  steps(q, {Step::hold(5, 1, 1), Step::hold(6, 1, 1), Step::hold(7, 1, 1)});
  q.run(1), q.c.runSequence(ONCE), q.set(ON, 1);
  for (int k = 0; k < 3; k++) {
    const unsigned long began = now;
    while (q.c.step == k) q.run(.4);
    TEST_ASSERT_GREATER_OR_EQUAL(1000, now - began);
  }
}
void a_ramp_goes_from_the_step_before() {
  Rig r;
  steps(r, {Step::hold(5, 1, 5), Step::ramp(12, 2, 60), Step::hold(3, 1, 20)});
  r.run(1), r.c.runSequence(ONCE), r.set(ON, 1);
  while (r.c.step < 1) r.run(.4);
  TEST_ASSERT_EQUAL(500, reg[R_VSET]);
  unsigned long began = now;
  int changes = 0, last = 500;
  while (r.c.step == 1) {
    r.run(.4);
    if (r.c.step != 1) break;
    double part = std::min(1.0, (now - began) / 60000.0);
    TEST_ASSERT_INT_WITHIN(25, 500 + 700 * part, reg[R_VSET]);  // a second is 12
    TEST_ASSERT_INT_WITHIN(35, 1000 + 1000 * part, reg[R_ISET]);
    TEST_ASSERT_GREATER_OR_EQUAL(last, reg[R_VSET]);
    changes += reg[R_VSET] != last, last = reg[R_VSET];
  }
  TEST_ASSERT_INT_WITHIN(4, 59, changes);
  TEST_ASSERT_EQUAL(1200, last);
  TEST_ASSERT_UINT32_WITHIN(3000, 61000, now - began);
  TEST_ASSERT_EQUAL(300, reg[R_VSET]);
  r.run(25);
  OFF(FINISHED);
}
void a_ramp_starts_from_zero_where_nothing_was_before() {
  Rig r;
  steps(r, {Step::ramp(6, 1, 6), Step::rest(3), Step::ramp(4, .5, 4)});
  r.run(1), r.c.runSequence(LOOP);
  TEST_ASSERT_TRUE(r.set(ON, 1));
  for (int round = 0; round < 2; round++) {
    TEST_ASSERT_LESS_THAN(60, reg[R_VSET]);
    TEST_ASSERT_EQUAL(1000, reg[R_ISET]);
    while (!r.c.step) r.run(.4);
    while (r.c.step == 1) r.run(.4);
    TEST_ASSERT_LESS_THAN(60, reg[R_VSET]);
    TEST_ASSERT_TRUE(reg[R_ON] && reg[R_ISET] == 500);
    while (r.c.step == 2) r.run(.4);
  }
  r.c.stopSequence(), r.set(VSET, 9);
  r.c.runSequence(ONCE);  // on a live output too
  TEST_ASSERT_LESS_THAN(60, reg[R_VSET]);
  setUp();
  Rig k;
  steps(k, {Step::hold(5, 1, 2), Step::ramp(2, .2, 5)});
  k.run(1), k.c.runSequence(STAY_ON), k.set(ON, 1), k.run(20);
  TEST_ASSERT_TRUE(reg[R_ON] && reg[R_VSET] == 200 && reg[R_ISET] == 200 && k.c.step == -1);
}
void a_ramp_that_is_not_taken_switches_off() {
  for (int which : {int(R_VSET), int(R_ISET)})
    for (bool ignored : {true, false}) {
      setUp();
      Rig r;
      steps(r, {Step::hold(5, 1, 2), Step::ramp(12, 2, 60)});
      r.run(1), r.c.runSequence(ONCE), r.set(ON, 1), r.run(15);
      TEST_ASSERT_TRUE(reg[R_ON] && r.c.step == 1);
      (ignored ? ignoreReg : badReg) = which, r.run(5);
      OFF(UNCONFIRMED);
    }
  setUp();
  Rig r;  // a change that arrives late is no reason
  steps(r, {Step::hold(5, 1, 2), Step::ramp(12, 2, 30)});
  r.run(1), r.c.runSequence(ONCE), r.set(ON, 1), r.run(10);
  ignoreReg = R_VSET, r.run(.9), ignoreReg = -1, r.run(3);
  TEST_ASSERT_TRUE(reg[R_ON] && r.c.step == 1);
}
void off_and_manual_changes_work_during_a_ramp() {
  Rig r;
  steps(r, {Step::ramp(12, 1, 60)});
  r.run(1), r.c.runSequence(LOOP), r.set(ON, 1), r.run(20);
  asked = offAt = 0;
  TEST_ASSERT_TRUE(r.set(ON, 0));
  TEST_ASSERT_EQUAL(1, offAt);
  r.run(60);
  OFF(NONE);
  TEST_ASSERT_EQUAL(1, onWrites);
  r.c.runSequence(ONCE), r.set(ON, 1), r.run(20), r.set(VSET, 7), r.run(60);
  TEST_ASSERT_TRUE(reg[R_ON] && reg[R_VSET] == 700 && r.c.step == -1);
}
void ramps_beyond_the_limits_do_not_start() {
  Rig r;
  steps(r, {Step::hold(5, 1, 2), Step::ramp(16, 1, 60)});
  r.run(1);
  TEST_ASSERT_EQUAL(1, r.c.badStep(r.c.seq));
  r.c.runSequence(ONCE);
  TEST_ASSERT_FALSE(r.set(ON, 1));
  TEST_ASSERT_EQUAL(0, onWrites);
  r.c.stopSequence(), r.c.seq.count = 0;
  TEST_ASSERT_FALSE(r.c.runSequence(ONCE));
  TEST_ASSERT_FALSE(r.c.armed);
}
// limit, current, whether that is the limit: as measured with 4 ohm on 2027-01-01, and with about 4 ohm the day before.
void only_a_current_at_the_limit_counts_while_the_voltage_rises() {
  const struct { uint16_t limit, i; bool real; } SEEN[] = {{200, 199, true}, {100, 100, true}, {50, 46, true}, {30, 26, true}, {20, 17, true}, {10, 7, true}, {5, 2, true},
      {400, 396, true}, {400, 376, false}, {1000, 790, false}, {512, 0, false}, {100, 8, false}, {20, 8, false}, {10, 0, false}, {6, 0, false}, {5, 0, true}, {2, 0, true}};  // 5 mA and less: the supply's word
  for (auto &q : SEEN) {
    setUp();
    Rig r;
    r.c.saved.stopOnCc = true;
    steps(r, {Step::ramp(5, q.limit / 1000.0, 60)});
    reg[R_I] = q.i, reg[R_CC] = 1;
    r.run(1), r.c.runSequence(ONCE), r.set(ON, 1), r.run(10);
    TEST_ASSERT_EQUAL_MESSAGE(!q.real, reg[R_ON], std::to_string(q.limit).c_str());
    TEST_ASSERT_EQUAL(q.real ? SEQUENCE_CC : NONE, r.c.why);
  }
  setUp();
  Rig r;  // a moment at the limit is not enough
  r.c.saved.stopOnCc = true;
  steps(r, {Step::ramp(5, 1, 60)});
  r.run(1), r.c.runSequence(ONCE), r.set(ON, 1);
  for (int k = 0; k < 10; k++) reg[R_I] = 1000, reg[R_CC] = 1, r.run(.8), reg[R_CC] = 0, r.run(.4);
  TEST_ASSERT_EQUAL(1, reg[R_ON]);
}
void chart_readings() {
  Rig r;
  TEST_ASSERT_EQUAL_HEX16(0xFFFF, readingOf(r.s, false).v);
  reg[R_V] = 6200, reg[R_I] = 6200, reg[R_CC] = 1, reg[R_PROTECT] = 2;
  r.run(1);
  Reading a = readingOf(r.s, false);
  TEST_ASSERT_EQUAL_HEX16(6200 | 0x4000, a.v);
  TEST_ASSERT_EQUAL_HEX16(6200 | 0x4000, a.i);
  reg[R_ON] = 1, reg[R_V] = 0xFFFF, reg[R_CC] = 0, reg[R_PROTECT] = 9;  // nonsense must not look like "no reading"
  r.s.poll();
  a = readingOf(r.s, false);
  TEST_ASSERT_EQUAL_HEX16(0x3FFF, a.v);
  TEST_ASSERT_EQUAL_HEX16(6200 | 0x6000, a.i);
  a = readingOf(r.s, true);
  TEST_ASSERT_EQUAL_HEX16(0xFFFF, a.v);
  TEST_ASSERT_EQUAL(1, a.i);
  reg[R_ID] = 60301, reg[R_I] = 2850, reg[R_PROTECT] = 0;
  r.run(1);
  TEST_ASSERT_EQUAL(2850, readingOf(r.s, false).i);
  reg[R_ID] = 60126;
  r.run(1);
  TEST_ASSERT_EQUAL_HEX16(0xFFFF, readingOf(r.s, false).v);
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(crc);
  RUN_TEST(never_on_by_itself);
  RUN_TEST(on_and_off);
  RUN_TEST(off_is_quick);
  RUN_TEST(an_ignored_off_is_not_reported_as_done);
  RUN_TEST(an_off_without_a_reading_after_it_is_not_reported_as_done);
  RUN_TEST(off_then_on_at_once);
  RUN_TEST(restart_switches_off);
  RUN_TEST(lost_link_switches_off);
  RUN_TEST(short_dropout_is_tolerated);
  RUN_TEST(off_is_retried_until_seen);
  RUN_TEST(unconfirmed_change_switches_off);
  RUN_TEST(switch_on_without_reply_goes_off_again);
  RUN_TEST(on_is_asked_for_only_once);
  RUN_TEST(failed_setting_never_reaches_on);
  RUN_TEST(ignored_setting_never_reaches_on);
  RUN_TEST(ignored_live_change_switches_off);
  RUN_TEST(auto_off_by_time);
  RUN_TEST(auto_off_by_charge);
  RUN_TEST(auto_off_by_low_current);
  RUN_TEST(sequence_waits_for_the_button_then_runs);
  RUN_TEST(sequence_repeats_until_stopped);
  RUN_TEST(sequence_can_keep_the_output_on);
  RUN_TEST(sequence_that_keeps_on_stays_off_after_an_off_step);
  RUN_TEST(auto_off_works_after_a_sequence_that_keeps_on);
  RUN_TEST(sequence_failing_step_switches_off);
  RUN_TEST(sequence_unsafe_after_approval_is_refused);
  RUN_TEST(keypad_switch_on_does_not_start_a_sequence);
  RUN_TEST(off_step_switches_off_and_back_on);
  RUN_TEST(off_step_last_and_repeated);
  RUN_TEST(nothing_comes_back_on_after_an_off_step_that_was_ended);
  RUN_TEST(switching_on_in_an_off_step_ends_the_sequence);
  RUN_TEST(off_step_that_does_not_go_off_ends_the_sequence);
  RUN_TEST(off_step_keeps_auto_off_counting);
  RUN_TEST(cc_needs_the_current_at_the_limit);
  RUN_TEST(cc_of_an_earlier_run_is_forgotten);
  RUN_TEST(sequence_stops_on_cc_only_if_asked);
  RUN_TEST(sequence_stop_on_cc_lets_a_step_settle);
  RUN_TEST(ramp_in_steps_of_10_mA);
  RUN_TEST(cc_in_steps_of_10_mA);
  RUN_TEST(an_unknown_supply_is_only_switched_off);
  RUN_TEST(another_model_at_a_new_address);
  RUN_TEST(voltage_limits);
  RUN_TEST(released_keypad);
  RUN_TEST(release_refused_while_guarding);
  RUN_TEST(silent_after_one_look_when_nobody_is_there);
  RUN_TEST(on_after_a_restart_goes_off_before_the_silence);
  RUN_TEST(connected_from_the_start_with_a_page_open);
  RUN_TEST(silent_half_a_minute_after_the_page);
  RUN_TEST(work_under_way_keeps_the_connection);
  RUN_TEST(disconnected_by_hand_stays_so);
  RUN_TEST(stays_connected_if_chosen);
  RUN_TEST(a_silent_supply_is_not_left_alone);
  RUN_TEST(another_address);
  RUN_TEST(settings_are_saved_once_a_minute);
  RUN_TEST(settings_survive_a_power_cut);
  RUN_TEST(settings_of_version_0_4_0_are_taken_over);
  RUN_TEST(steps_of_older_versions_are_kept);
  RUN_TEST(no_steps_are_kept_too_and_rubbish_is_not);
  RUN_TEST(the_page_has_the_same_checksum);
  RUN_TEST(a_long_sequence_keeps_to_its_time);
  RUN_TEST(a_ramp_goes_from_the_step_before);
  RUN_TEST(a_ramp_starts_from_zero_where_nothing_was_before);
  RUN_TEST(a_ramp_that_is_not_taken_switches_off);
  RUN_TEST(off_and_manual_changes_work_during_a_ramp);
  RUN_TEST(ramps_beyond_the_limits_do_not_start);
  RUN_TEST(only_a_current_at_the_limit_counts_while_the_voltage_rises);
  RUN_TEST(chart_readings);
  return UNITY_END();
}
