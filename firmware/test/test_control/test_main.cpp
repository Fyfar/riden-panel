// The output rules, tested against a simulated supply: pio test -e native
#include "../sim.h"
#include <string>
#include "../../src/history.h"
#include "../../src/saver.h"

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
  r.c.saved.steps = 2, r.c.saved.step[1].v = STEP_OFF;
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
  TEST_ASSERT_EQUAL(2, r.c.badStep(r.c.saved));
  TEST_ASSERT_FALSE(r.set(ON, 1));
  TEST_ASSERT_EQUAL(0, onWrites);
  TEST_ASSERT_TRUE(r.c.armed);
}
static void offInTheMiddle(Rig &r, End end) {
  r.c.saved.step[1].v = STEP_OFF;  // 5 V, off, 12 V, each for 10 s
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
  r.c.saved.steps = 2, r.c.saved.step[1].v = STEP_OFF;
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
  r.c.saved.step[1].v = STEP_OFF;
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
  q.c.saved.step[1].secs = 20;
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
void sequence_stops_on_cc_only_if_asked() {
  Rig r;
  r.run(1), reg[R_CC] = 1, r.c.runSequence(LOOP), r.set(ON, 1), r.run(60);
  TEST_ASSERT_TRUE(r.c.step >= 0);
  r.c.saved.stopOnCc = true, r.run(1);  // also while it runs
  OFF(SEQUENCE_CC);
  TEST_ASSERT_EQUAL(-1, r.c.step);
  r.run(60);
  TEST_ASSERT_EQUAL(1, onWrites);
  r.set(ON, 1), r.run(60);  // without a sequence CC is normal
  TEST_ASSERT_EQUAL(1, reg[R_ON]);
  setUp();
  Rig q;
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
  r.c.saved.stopOnCc = true;
  r.run(1), r.c.runSequence(LOOP), r.set(ON, 1);
  reg[R_CC] = 1, r.run(0.8), reg[R_CC] = 0, r.run(4);
  TEST_ASSERT_EQUAL(0, r.c.step);
  reg[R_CC] = 1, r.run(0.4);  // later the first reading counts
  OFF(SEQUENCE_CC);
  setUp();
  Rig q;
  q.c.saved.stopOnCc = true;
  for (Step &x : q.c.saved.step) x.secs = 1;
  q.run(1), q.c.runSequence(LOOP), q.set(ON, 1);
  reg[R_CC] = 1, q.run(6);
  TEST_ASSERT_EQUAL(SEQUENCE_CC, q.c.why);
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
  r.c.saved.steps = 3, r.c.saved.step[0] = {5, 1, 60}, r.c.saved.step[1] = {STEP_OFF, 0, 60}, r.c.saved.step[2] = {6, 1, 60};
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
  e.page = true, e.go(2), e.c.saved.steps = 1, e.c.saved.step[0] = {5, 1, 10}, e.c.runSequence(LOOP), e.set(ON, 1), e.page = false, e.go(3600);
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

static Saved inFlash;
static int saves;
static bool save(const Saved &s) {
  if (!memcmp(&s, &inFlash, sizeof s)) return false;
  inFlash = s;
  return ++saves;
}
void settings_are_saved_once_a_minute() {
  Saver q(save);
  Saved s;
  saves = 0, inFlash = s;
  q.store(s);  // nothing new, so the next change still goes at once
  TEST_ASSERT_EQUAL(0, saves);
  now = 0u - 300000;  // millis() starts again halfway
  for (int k = 1; k <= 600; k++, now = uint32_t(now + 1000)) {
    s.ruleVal[BY_TIME] = k;
    q.store(s), q.tick();
    if (k == 1) TEST_ASSERT_EQUAL(1, saves);
  }
  TEST_ASSERT_LESS_OR_EQUAL(11, saves);
  now += 60000, q.tick();
  TEST_ASSERT_LESS_OR_EQUAL(11, saves);
  TEST_ASSERT_EQUAL_FLOAT(600, inFlash.ruleVal[BY_TIME]);
  s.ruleVal[BY_TIME] = 7, q.store(s);
  TEST_ASSERT_EQUAL_FLOAT(600, inFlash.ruleVal[BY_TIME]);
  q.flush();  // a restart is coming
  TEST_ASSERT_EQUAL_FLOAT(7, inFlash.ruleVal[BY_TIME]);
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
  RUN_TEST(sequence_stops_on_cc_only_if_asked);
  RUN_TEST(sequence_stop_on_cc_lets_a_step_settle);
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
  RUN_TEST(chart_readings);
  return UNITY_END();
}
