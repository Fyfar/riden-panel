// Which requests are accepted: pio test -e native
#include "../sim.h"
#include "../../src/guard.h"
#include "../../src/state.h"
#include <stdio.h>
#include <stdlib.h>
#include <string>

void tearDown() {}

static void few_at_once() {
  TEST_ASSERT_TRUE(admitted(ASK_LONG, 1, 2, 20000) && admitted(ASK_SHORT, 2, 2, 20000));
  TEST_ASSERT_FALSE(admitted(ASK_LONG, 2, 2, 20000));
  TEST_ASSERT_FALSE(admitted(ASK_LONG, 0, 3, 20000) || admitted(ASK_SHORT, 0, 3, 20000));
}

static void little_memory() {
  TEST_ASSERT_TRUE(admitted(ASK_LONG, 0, 0, 6000) && admitted(ASK_SHORT, 0, 0, 6000));
  TEST_ASSERT_FALSE(admitted(ASK_LONG, 0, 0, 5999) || admitted(ASK_SHORT, 0, 0, 5999));
}

static void off_always() { TEST_ASSERT_TRUE(admitted(ASK_OFF, 2, 9, 0)); }

static void off_cancels_what_waits() {
  Queue<int> q;
  std::string gone;
  const auto cancel = [&](int job) { gone += std::to_string(job); };
  for (int k = 1; k <= 8; k++) {
    TEST_ASSERT_TRUE(q.room(false, cancel));
    q.add(k);
  }
  TEST_ASSERT_FALSE(q.room(false, cancel));
  TEST_ASSERT_EQUAL_STRING("", gone.c_str());
  TEST_ASSERT_TRUE(q.room(true, cancel));  // also when it is full
  q.add(9);
  TEST_ASSERT_EQUAL_STRING("12345678", gone.c_str());
  TEST_ASSERT_TRUE(q.room(false, cancel));
  q.add(10);
  TEST_ASSERT_EQUAL(9, q.take());
  TEST_ASSERT_EQUAL(10, q.take());
  TEST_ASSERT_TRUE(q.empty());
}

static void a_late_on_is_refused() {
  for (uint32_t t : {20000u, 0xFFFFF000u}) {  // also while millis() starts again
    Presses p;
    TEST_ASSERT_TRUE(p.fresh(t, t) && p.fresh(t, t + 5000));
    TEST_ASSERT_FALSE(p.fresh(t, t + 5001));
    p.off(t + 1000);  // asked for after On, but it got here first
    TEST_ASSERT_FALSE(p.fresh(t, t + 1100) || p.fresh(t + 1000, t + 1100));
    TEST_ASSERT_TRUE(p.fresh(t + 1001, t + 1100));  // the page has heard from the board since, so On is the newer wish
  }
  TEST_ASSERT_FALSE(Presses().fresh(90000, 3000));  // from before a restart
}

// web/test/state.json is what the page's own tests read. After a wanted change: STATE_JSON=write pio test -e native -f test_guard
static void the_page_reads_this_state() {
  Supply s;
  Control c{s};
  Log log{s, c};
  TEST_ASSERT_TRUE(s.poll(true));
  char out[STATE_SIZE], was[STATE_SIZE] = "";
  const int n = stateJson(out, s, c, log, {"esp32c3", "1.2.3", "192.168.1.20", "", "ridenpanel", "Power On", -60, 20, 0, false, 61234, 20000, 3});
  TEST_ASSERT_LESS_THAN(STATE_SIZE, n);
  if (getenv("STATE_JSON")) {
    FILE *f = fopen("web/test/state.json", "wb");
    TEST_ASSERT_TRUE(f && fwrite(out, 1, n, f) == size_t(n) && !fclose(f));
  }
  FILE *f = fopen("web/test/state.json", "rb");
  TEST_ASSERT_NOT_NULL(f);
  TEST_ASSERT_GREATER_THAN(0, fread(was, 1, sizeof was - 1, f));
  fclose(f);
  TEST_ASSERT_EQUAL_STRING(was, out);
}

static void the_longest_state_fits() {
  Supply s;
  Control c{s};
  Log log{s, c};
  memset(s.regs, 0xFF, sizeof s.regs), memset(s.prot, 0xFF, sizeof s.prot), memset(s.opts, 0xFF, sizeof s.opts);
  s.regs[R_ID] = 60185, s.address = 247, c.events.changes = 0xFFFFFFFF;
  c.seq.count = MAX_STEPS, c.step = 29, c.seq.step[29].ms = 86400000, c.why = SEQUENCE_CC;
  for (int k = 0; k < RULES; k++) c.saved.ruleOn[k] = true, c.saved.ruleVal[k] = 10000, c.progress[k] = 1;
  log.id = log.startTime = log.rows = 0xFFFFFFFF, log.every = log.marks = 65535;
  const std::string pass(63, 'x');
  char out[STATE_SIZE];
  const int n = stateJson(out, s, c, log, {"esp32c3", "10.10.10-test", "255.255.255.255", "Riden-Panel-FFFF", pass.c_str(),
    "Fatal exception:29 flag:2 (Exception) epc1:0x40200000 epc2:0x00000000 epc3:0x00000000 excvaddr:0x00000000 depc:0x00000000", -100, 20, 4, false, 0xFFFFFFFF, 50000, 0xFFFFFFFF});
  TEST_ASSERT_LESS_THAN(STATE_SIZE, n);
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(few_at_once);
  RUN_TEST(little_memory);
  RUN_TEST(off_always);
  RUN_TEST(off_cancels_what_waits);
  RUN_TEST(a_late_on_is_refused);
  RUN_TEST(the_page_reads_this_state);
  RUN_TEST(the_longest_state_fits);
  return UNITY_END();
}
