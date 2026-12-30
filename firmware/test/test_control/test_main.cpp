// The output rules, tested against a simulated supply: pio test -e native
#include <string.h>
#include <unity.h>
#include "../../src/control.h"

static unsigned long now;
static uint16_t reg[128];
static bool dead;          // the supply doesn't answer
static int loseReplies;    // carries out the next writes but loses the replies
static int onWrites;       // how often the output was told to go on
static int ignoreReg = -1; // writes to this register are confirmed but ignored
static int badReg = -1;    // writes to this register fail

unsigned long millis() { return now; }

bool lineAsk(const uint8_t *q, size_t n, uint8_t *r, size_t len) {
  now += dead ? 300 : 142;
  uint16_t addr = q[2] << 8 | q[3], val = q[4] << 8 | q[5];
  if (dead || n != 8 || crc16(q, 6) != (q[6] | q[7] << 8) || (q[1] == 6 && addr == badReg)) return false;
  if (q[1] == 6) {
    if (addr == R_ON && val) onWrites++;
    if (addr != ignoreReg) reg[addr] = val;
    if (loseReplies > 0) return loseReplies--, false;
    memcpy(r, q, 8);
    return true;
  }
  r[0] = 1, r[1] = 3, r[2] = 2 * val;
  for (int i = 0; i < val; i++) r[3 + 2 * i] = reg[addr + i] >> 8, r[4 + 2 * i] = reg[addr + i];
  uint16_t c = crc16(r, len - 2);
  r[len - 2] = c, r[len - 1] = c >> 8;
  return true;
}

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

void setUp() {
  now = 1000;
  memset(reg, 0, sizeof reg);
  dead = false, loseReplies = onWrites = 0, badReg = ignoreReg = -1;
  reg[R_VIN] = 2008, reg[R_VSET] = 500, reg[R_ISET] = 1000, reg[R_OVP] = 1600, reg[R_OCP] = 3000, reg[R_I] = 500;
}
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
  TEST_ASSERT_TRUE(r.c.runSequence(true));
  r.set(VSET, 9), r.set(ISET, 2), r.set(BUZZ, 1), r.c.stopSequence();
  r.c.runSequence(true);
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
void off_then_on_at_once() {
  Rig r;
  r.run(1), r.set(ON, 1), r.c.off(REFUSED);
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
  TEST_ASSERT_TRUE(r.c.runSequence(false));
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
  q.run(1), q.set(ON, 1), q.c.runSequence(false);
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
  r.run(1), r.c.runSequence(false), r.run(30);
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
  r.run(1), r.set(ON, 1), r.c.runSequence(true), r.run(100);
  TEST_ASSERT_TRUE(r.c.step >= 0);
  r.set(VSET, 7), r.run(30);
  TEST_ASSERT_EQUAL(-1, r.c.step);
  TEST_ASSERT_EQUAL(700, reg[R_VSET]);
}
void sequence_failing_step_switches_off() {
  Rig r;
  r.run(1), r.set(ON, 1), r.c.runSequence(false);
  badReg = R_VSET, r.run(12);
  OFF(UNCONFIRMED);
}
void sequence_unsafe_after_approval_is_refused() {
  Rig r;
  r.run(1), r.c.runSequence(false), r.set(OVP, 10);
  TEST_ASSERT_EQUAL(2, r.c.badStep());
  TEST_ASSERT_FALSE(r.set(ON, 1));
  TEST_ASSERT_EQUAL(0, onWrites);
  TEST_ASSERT_FALSE(r.c.armed);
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
  r.run(1), r.c.runSequence(false);
  TEST_ASSERT_FALSE(r.c.release(true));
  r.c.stopSequence(), r.c.setRule(BY_TIME, true, 1), r.set(ON, 1);
  TEST_ASSERT_FALSE(r.c.release(true));
  r.set(ON, 0);
  TEST_ASSERT_TRUE(r.c.release(true));
}
void keypad_switch_on_does_not_start_a_sequence() {
  Rig r;
  r.run(1), r.c.runSequence(false);
  reg[R_ON] = 1, r.run(20);
  TEST_ASSERT_EQUAL(-1, r.c.step);
  TEST_ASSERT_EQUAL(500, reg[R_VSET]);
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(crc);
  RUN_TEST(never_on_by_itself);
  RUN_TEST(on_and_off);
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
  RUN_TEST(sequence_failing_step_switches_off);
  RUN_TEST(sequence_unsafe_after_approval_is_refused);
  RUN_TEST(keypad_switch_on_does_not_start_a_sequence);
  RUN_TEST(voltage_limits);
  RUN_TEST(released_keypad);
  RUN_TEST(release_refused_while_guarding);
  return UNITY_END();
}
