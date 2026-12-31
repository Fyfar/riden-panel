// Which requests are accepted: pio test -e native
#include "../sim.h"
#include "../../src/guard.h"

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

int main() {
  UNITY_BEGIN();
  RUN_TEST(few_at_once);
  RUN_TEST(little_memory);
  RUN_TEST(off_always);
  return UNITY_END();
}
