// The SCPI commands against a simulated supply: pio test -e native
#include "../sim.h"
#include "../../src/scpi.h"

static int stored;

struct Rig {
  Supply s;
  Control c{s};
  Scpi p{s, c, [](const Control &) { stored++; }};
  Rig() { c.tick(); }
  void run(double seconds) {
    for (unsigned long end = now + seconds * 1000; now < end; now += 400) c.tick();
  }
};
void tearDown() {}

#define ASK(line, answer) TEST_ASSERT_EQUAL_STRING(answer, r.p.run(line).c_str()); TEST_ASSERT_EQUAL_STRING("", r.p.errors().c_str())
#define DO(line) ASK(line, "")
// Refused as a whole: the error is reported and nothing has reached the supply.
#define REFUSED(line, code) { \
  uint16_t before[128]; memcpy(before, reg, sizeof reg); \
  TEST_ASSERT_EQUAL_STRING("", r.p.run(line).c_str()); \
  TEST_ASSERT_TRUE_MESSAGE(r.p.refused, line); \
  std::string e = r.p.errors(); \
  TEST_ASSERT_EQUAL_STRING_LEN_MESSAGE(code, e.c_str(), strlen(code), e.c_str()); \
  TEST_ASSERT_EQUAL_MEMORY(before, reg, sizeof reg); }

void settings() {
  Rig r;
  DO("VOLT 5.25;CURR 500 mA");
  TEST_ASSERT_EQUAL(525, reg[R_VSET]);
  TEST_ASSERT_EQUAL(500, reg[R_ISET]);
  ASK("volt?;:source:current:level?", "5.25;0.500\n");
  DO("APPL 3.3,0.25");
  ASK("APPL?", "3.30,0.250\n");
  DO("VOLT:PROT 18V;:CURR:PROT 2");
  TEST_ASSERT_EQUAL(1800, reg[R_OVP]);
  ASK("VOLT MAX;VOLT?;VOLT MIN;VOLT?", "19.03;0.00\n");
  ASK("*IDN?", "Riden,RK6006,0,test\n");
  DO("DISP:BRIG 3;:SYST:BEEP:STAT ON;:OUTP:PON OFF");
}
// The same settings in the units of another model.
static void be(uint16_t id, int volts, int amps) {
  reg[R_ID] = id, reg[R_VSET] = 5 * volts, reg[R_ISET] = amps, reg[R_OVP] = 16 * volts, reg[R_OCP] = 3 * amps, reg[R_I] = 0;
}
void steps_of_10_mA() {
  be(60121, 100, 100);
  Rig r;
  ASK("*IDN?", "Riden,RD6012,0,test\n");
  DO("CURR:PROT 12.2;:CURR 12.1");
  TEST_ASSERT_EQUAL(1210, reg[R_ISET]);
  TEST_ASSERT_EQUAL(1220, reg[R_OCP]);
  REFUSED("CURR 12.2", "-222,");
  DO("OUTP ON;:CURR 1.234");  // rounded, or it would differ when read back
  TEST_ASSERT_EQUAL(123, reg[R_ISET]);
  TEST_ASSERT_EQUAL(1, reg[R_ON]);
  ASK("CURR?;CURR MAX;CURR?", "1.230;12.100\n");
  reg[R_V] = 1000, reg[R_I] = 950, reg[R_P + 1] = 9500;
  ASK("MEAS:ALL?", "10.00,9.500,95.00\n");
  REFUSED("SEQ:CLE;ADD HOLD,5,1.005,10", "-222,");
  DO("SEQ:CLE;ADD HOLD,5,12.1,10");
  DO("OUTP:AUTO:CURR 12");
  reg[R_MEMORY + 4] = 330, reg[R_MEMORY + 5] = 1150;
  DO("*RCL 1;*SAV 2");
  TEST_ASSERT_EQUAL(1150, reg[R_ISET]);
  TEST_ASSERT_EQUAL(1150, reg[R_MEMORY + 9]);
}
void more_digits() {
  be(60065, 1000, 10000);
  Rig r;
  DO("VOLT 5.25;CURR 0.5;:VOLT:PROT 62;:CURR:PROT 6.2;:OUTP ON");
  TEST_ASSERT_EQUAL(5250, reg[R_VSET]);
  TEST_ASSERT_EQUAL(5000, reg[R_ISET]);
  TEST_ASSERT_EQUAL(62000, reg[R_OVP]);
  TEST_ASSERT_EQUAL(62000, reg[R_OCP]);
  TEST_ASSERT_EQUAL(1, reg[R_ON]);
  reg[R_V] = 5247, reg[R_I] = 4996, reg[R_P] = 0, reg[R_P + 1] = 2621;
  ASK("MEAS:ALL?;VOLT?;CURR?", "5.25,0.500,2.62;5.25;0.500\n");
  be(60185, 1000, 1000), reg[R_ON] = 0;
  Rig q;
  {
    Rig &r = q;
    DO("CURR:PROT 18.2;:CURR 18.1");
  }
  TEST_ASSERT_EQUAL(18100, reg[R_ISET]);
}
void unknown_models_are_left_alone() {
  for (uint16_t id : {60126, 60067, 60125, 1}) {
    setUp();
    be(id, 100, 100);
    Rig r;
    for (const char *line : {"OUTP ON", "VOLT 5", "CURR 1", "VOLT:PROT 6", "SYST:BEEP:STAT ON", "DISP:BRIG 1", "*SAV 1", "*RCL 1", "SEQ:RUN", "MEAS:ALL?"}) REFUSED(line, "-221,");
    r.p.run("OUTP ON");
    TEST_ASSERT_TRUE(r.p.errors().find(std::to_string(id)) != std::string::npos);
    reg[R_ON] = 1;
    DO("OUTP OFF");
    TEST_ASSERT_EQUAL(0, reg[R_ON]);
    DO("SYST:LOC;REM");
    TEST_ASSERT_EQUAL(0, onWrites);
  }
}
void a_bad_part_stops_the_whole_line() {
  Rig r;
  REFUSED("VOLT 99;OUTP ON", "-222,");
  REFUSED("OUTP ON;VOLT 99", "-222,");
  REFUSED("VOLT 6;CURR 99", "-222,");
  REFUSED("VOLT -1", "-222,");
  REFUSED("VOLT 6;FOO", "-113,");
  REFUSED("VOLT 6;FOO?", "-113,");
  REFUSED("VOLT 6;CURR", "-109,");
  REFUSED("VOLT 6;CURR 1,2", "-108,");
  REFUSED("VOLT 6;CURR abc", "-");
  REFUSED("VOLT 6;CURR 1 V", "-131,");
  REFUSED("VOLT 6;OUTP MAYBE", "-");
  REFUSED("VOLT NAN", "-");
  REFUSED("OUTP:PON ON", "-222,");
  REFUSED("*SAV 0", "-222,");
  REFUSED("*RCL 10", "-222,");
  REFUSED("OUTP:AUTO:TIME 0", "-222,");
  REFUSED("OUTP:AUTO:TIME:STAT ON;:VOLT 99", "-222,");
  TEST_ASSERT_FALSE(r.c.saved.ruleOn[BY_TIME]);
  TEST_ASSERT_EQUAL(0, onWrites);
  r.p.run("VOLT 99");
  TEST_ASSERT_EQUAL_STRING("-222,\"Data out of range;voltage must be 0 to 19.03\"\n", r.p.errors().c_str());
}
void a_bad_line_leaves_a_live_output_on() {
  Rig r;
  DO("OUTP ON");
  REFUSED("OUTP OFF;VOLT 99", "-222,");
  REFUSED("GARBAGE", "-113,");
  r.run(2);
  TEST_ASSERT_EQUAL(1, reg[R_ON]);
  DO("OUTP OFF");
  TEST_ASSERT_EQUAL(0, reg[R_ON]);
}
void output_order() {
  Rig r;
  badReg = R_VSET;  // the setting fails, so the output must never go on
  r.p.run("OUTP ON;VOLT 6");
  TEST_ASSERT_TRUE(r.p.failed);
  TEST_ASSERT_EQUAL_STRING_LEN("-240,", r.p.errors().c_str(), 5);
  TEST_ASSERT_EQUAL(0, onWrites);
  badReg = -1;
  ASK("OUTP ON;OUTP?;OUTP:MODE?;:OUTP OFF;:OUTP?;:OUTP:MODE?;OFF:REAS?", "1;CV;0;OFF;NONE\n");
  TEST_ASSERT_EQUAL(1, onWrites);
}
void a_failure_stops_the_rest() {
  Rig r;
  badReg = R_VSET;
  TEST_ASSERT_EQUAL_STRING("", r.p.run("VOLT 6;VOLT?;CURR 2;OUTP ON;*IDN?").c_str());
  TEST_ASSERT_TRUE(r.p.failed);
  TEST_ASSERT_EQUAL(1000, reg[R_ISET]);
  TEST_ASSERT_EQUAL(0, onWrites);
}
void readings() {
  Rig r;
  reg[R_V] = 498, reg[R_P + 1] = 249;
  ASK("MEAS:VOLT?;CURR?;POW?", "4.98;0.500;2.49\n");
  reg[R_V] = 400;
  ASK("FETC:VOLT?", "4.98\n");
  ASK("MEAS:ALL?", "4.00,0.500,2.49\n");
  ASK("MEAS:INP?", "20.08\n");
}
void auto_off() {
  Rig r;
  stored = 0;
  DO("OUTP:AUTO:TIME 0.1;TIME:STAT ON");
  ASK("OUTP:AUTO:TIME?;TIME:STAT?", "0.100;1\n");
  TEST_ASSERT_TRUE(stored > 0);
  DO("OUTP ON");
  r.run(10);
  ASK("OUTP?;OUTP:OFF:REAS?", "0;TIME\n");
}
void sequence() {
  Rig r;
  DO("SEQ:CLE;ADD HOLD,3,1,5;ADD HOLD,4 V,1 A,5 s");
  ASK("SEQ:STEP?", "HOLD,3.00,1.000,5;HOLD,4.00,1.000,5\n");
  for (const char *line : {"SEQ:LIST 3,1,5", "SEQ:LIST?"}) REFUSED(line, "-113,");  // up to version 0.4.0
  REFUSED("SEQ:CLE;ADD HOLD,17,1,5;RUN", "-221,");
  ASK("SEQ:STEP?", "HOLD,3.00,1.000,5;HOLD,4.00,1.000,5\n");
  ASK("SEQ:RUN;STAT?", "WAIT\n");
  r.run(10);
  TEST_ASSERT_EQUAL(0, onWrites);
  REFUSED("SEQ:CLE;ADD HOLD,3,1,5", "-221,");
  ASK("OUTP ON;:SEQ:STAT?", "1\n");
  r.run(7);
  ASK("SEQ:STAT?;:VOLT?", "2;4.00\n");
  DO("SEQ:STOP");
  ASK("SEQ:STAT?;:OUTP?", "IDLE;1\n");
}
void sequence_step_by_step() {
  Rig r;
  int before = stored;
  DO("SEQ:CLE");
  ASK("SEQ:COUN?", "0\n");
  ASK("SEQ:STEP?", "\n");
  REFUSED("SEQ:RUN", "-221,");
  REFUSED("SEQ:ADD OFF,5", "-224,");
  DO("SEQ:ADD HOLD,5,1,10");
  DO("SEQ:ADD ramp,12 V,500 mA,60 s");
  REFUSED("SEQ:ADD HOLD,61,1,10", "-222,");
  REFUSED("SEQ:ADD HOLD,5.005,1,10", "-222,");
  REFUSED("SEQ:ADD HOLD,5,0.0005,10", "-222,");
  REFUSED("SEQ:ADD HOLD,5,1", "-109,");
  REFUSED("SEQ:ADD OFF,5,1", "-108,");
  REFUSED("SEQ:ADD OFF,0", "-222,");
  REFUSED("SEQ:ADD JUMP,5,1,1", "-224,");
  DO("SEQ:ADD OFF,5");
  ASK("SEQ:COUN?", "3\n");
  ASK("SEQ:STEP?", "HOLD,5.00,1.000,10;RAMP,12.00,0.500,60;OFF,5\n");
  ASK("SEQ:STEP? 2", "RAMP,12.00,0.500,60\n");
  REFUSED("SEQ:STEP? 4", "-222,");
  REFUSED("SEQ:STEP? 0", "-222,");
  TEST_ASSERT_EQUAL(before + 4, stored);
  ASK("SEQ:RUN;STAT?", "WAIT\n");
  REFUSED("SEQ:CLE", "-221,");
  REFUSED("SEQ:ADD OFF,5", "-221,");
  TEST_ASSERT_EQUAL(0, onWrites);
  DO("SEQ:STOP;CCST OFF");
  DO("SEQ:RUN");
  ASK("SEQ:STOP;ADD OFF,5;COUN?", "4\n");  // stopped earlier in the same line
  DO("SEQ:CLE;ADD HOLD,5,1,10;ADD RAMP,12,0.5,60;ADD OFF,5");
  REFUSED("SEQ:CLE;ADD HOLD,1,1,1;ADD HOLD,99,1,1", "-222,");  // all of a line or nothing
  ASK("SEQ:COUN?", "3\n");
  REFUSED("SEQ:CLE;RUN", "-221,");
  ASK("SEQ:CLE;ADD HOLD,1,1,1.5;COUN?", "1\n");
  ASK("SEQ:STEP?", "HOLD,1.00,1.000,1.5\n");
  for (const char *line : {"SEQ:RUN;CLE", "SEQ:RUN;ADD OFF,5"}) REFUSED(line, "-221,");
  ASK("SEQ:STAT?", "IDLE\n");
}
void thirty_steps() {
  Rig r;
  int before = stored;
  std::string line = ":SEQ:CLE", want;
  for (int k = 0; k < 30; k++) line += ";ADD RAMP,15.25,6.100,86400", want += (k ? ";" : "") + std::string("RAMP,15.25,6.100,86400");
  TEST_ASSERT_LESS_THAN(950, line.size());  // a request of the page has 1000 characters
  DO(line.c_str());
  TEST_ASSERT_EQUAL(before + 1, stored);
  std::string got = r.p.run("SEQ:STEP?");
  TEST_ASSERT_EQUAL_STRING((want + "\n").c_str(), got.c_str());
  TEST_ASSERT_LESS_THAN(1000, got.size());  // what port 5025 can send at once
  REFUSED("SEQ:ADD HOLD,1,1,1", "-223,");
  REFUSED("SEQ:STEP?;STEP? 1", "-223,");  // or a line full of these would use up the memory
  ASK("SEQ:STEP? 1;COUN?", "RAMP,15.25,6.100,86400;30\n");
  DO("SEQ:CLE;ADD HOLD,1,1,1;ADD HOLD,2,1,1");
  std::string many = "SEQ:STEP?";
  for (int k = 0; k < 15; k++) many += ";STEP?";
  REFUSED(many.c_str(), "-223,");
  ASK("SEQ:COUN?", "2\n");
}
void sequence_ends() {
  Rig r;
  DO("SEQ:CLE;ADD HOLD,3,1,2;ADD HOLD,4,1,2;RUN keep;:OUTP ON"), r.run(9);
  ASK("SEQ:STAT?;:OUTP?;:VOLT?", "IDLE;1;4.00\n");
  DO("SEQ:RUN LOOP"), r.run(9);
  TEST_ASSERT_GREATER_OR_EQUAL(0, r.c.step);
  DO("SEQ:RUN"), r.run(9);  // KEEP is not remembered
  ASK("SEQ:STAT?;:OUTP?;OUTP:OFF:REAS?", "IDLE;0;FINISHED\n");
  REFUSED("SEQ:RUN FOREVER", "-224,");
}
void sequence_with_off() {
  Rig r;
  DO("SEQ:CLE;ADD HOLD,3,1,5;ADD off,5;ADD HOLD,4,1,5");
  ASK("SEQ:STEP?", "HOLD,3.00,1.000,5;OFF,5;HOLD,4.00,1.000,5\n");
  REFUSED("SEQ:CLE;ADD OFF,5", "-224,");
  REFUSED("SEQ:ADD HOLD,-1,1,5", "-222,");
  REFUSED("SEQ:ADD HOLD,3,OFF,5", "-");
  REFUSED("VOLT OFF", "-");
  DO("SEQ:RUN;:OUTP ON"), r.run(7);
  ASK("SEQ:STAT?;:OUTP?;:OUTP:OFF:REAS?", "2;0;NONE\n");
  DO("SEQ:RUN"), r.run(10);  // starts over, so it waits again
  ASK("SEQ:STAT?;:OUTP?", "WAIT;0\n");
}
void sequence_stop_on_cc() {
  Rig r;
  int before = stored;
  ASK("SEQ:CCST?", "0\n");
  ASK("SEQ:CCST ON;CCST?", "1\n");
  TEST_ASSERT_EQUAL(before + 1, stored);
  REFUSED("SEQ:CCST OFF;:FOO", "-113,");
  DO("SEQ:CLE;ADD HOLD,3,1,5;RUN;:OUTP ON");
  reg[R_I] = 1000, reg[R_CC] = 1, r.run(3);
  ASK("OUTP?;OUTP:OFF:REAS?;:SEQ:STAT?;CCST?", "0;CC;IDLE;1\n");
}
void waiting_sequence_beyond_new_limits() {
  Rig r;
  DO("SEQ:CLE;ADD HOLD,5,1,5;RUN");
  REFUSED("VOLT:PROT 4;:OUTP ON", "-221,");
  REFUSED("OUTP ON;:VOLT:PROT 4", "-221,");
  DO("VOLT:PROT 4");
  REFUSED("OUTP ON", "-221,");
  REFUSED("SEQ:RUN", "-221,");
  TEST_ASSERT_TRUE(r.c.armed);
  TEST_ASSERT_EQUAL(0, onWrites);
  DO("VOLT:PROT 6;:OUTP ON");
  ASK("SEQ:STAT?", "1\n");
}
void memories() {
  Rig r;
  DO("APPL 7,0.7;VOLT:PROT 15;*SAV 3;:VOLT 5;VOLT:PROT 18;*RCL 3");
  ASK("APPL?;VOLT:PROT?", "7.00,0.700;18.00\n");
  reg[R_MEMORY + 4 * 5] = 4000;
  REFUSED("CURR 0.1;*RCL 5", "-221,");
}
void keypad() {
  Rig r;
  DO("OUTP ON;:SYST:LOC");
  TEST_ASSERT_TRUE(r.c.released);
  REFUSED("VOLT 6", "-221,");
  REFUSED("MEAS:VOLT?", "-221,");
  reg[R_LOCK] = 1;
  ASK("SYST:KLOC?", "0\n");
  ASK("SYST:REM;KLOC?;:VOLT 6", "1\n");
  TEST_ASSERT_EQUAL(600, reg[R_VSET]);
  DO("SYST:LOC");
  now += 60000;
  DO("OUTP OFF");
  TEST_ASSERT_EQUAL(0, reg[R_ON]);
  TEST_ASSERT_FALSE(r.c.released);
}
static void unused(Control &c) {  // nobody was there for a while
  for (int k = 0; k < 100; k++) now += 400, c.tick();
  c.attend(false);
  TEST_ASSERT_TRUE(c.released && !c.byUser);
}
void a_command_connects() {
  Rig r;
  unused(r.c), reg[R_VSET] = 700;
  ASK("VOLT?", "7.00\n");
  unused(r.c);
  DO("VOLT 6;:OUTP ON");
  TEST_ASSERT_TRUE(reg[R_VSET] == 600 && reg[R_ON] == 1);
  unused(r.c), asked = offAt = 0;
  DO("OUTP OFF");
  TEST_ASSERT_EQUAL(1, offAt);  // still before any reading
  unused(r.c);
  DO("SYST:LOC");
  TEST_ASSERT_TRUE(r.c.released && r.c.byUser);
  REFUSED("VOLT 6", "-221,");
}
void keypad_refused_while_guarding() {
  Rig r;
  DO("OUTP:AUTO:TIME 5;TIME:STAT ON;:OUTP ON");
  REFUSED("SYST:LOC", "-221,");
  r.p.run("VOLT 6;:SYST:LOC;:VOLT 7");  // known only once the line is under way
  TEST_ASSERT_TRUE(r.p.failed);
  TEST_ASSERT_EQUAL_STRING_LEN("-221,", r.p.errors().c_str(), 5);
  TEST_ASSERT_EQUAL(600, reg[R_VSET]);
  TEST_ASSERT_EQUAL(1, reg[R_ON]);
  DO("OUTP OFF;:SYST:LOC");
  TEST_ASSERT_TRUE(r.c.released);
}
void nothing_goes_on_during_an_update() {
  Rig r;
  r.c.updating = true;
  REFUSED("OUTP ON", "-221,");
  REFUSED("VOLT 6", "-221,");
  REFUSED("SYST:LOC", "-221,");
  int32_t want[FIELDS];
  for (int32_t &w : want) w = -1;
  want[ON] = 1;
  TEST_ASSERT_FALSE(r.c.change(want));
  TEST_ASSERT_EQUAL(0, onWrites);
  DO("OUTP OFF");
}
void off_goes_first_while_the_keypad_is_unlocked() {
  Rig r;
  DO("OUTP ON;:SYST:LOC");
  now += 10000;
  asked = offAt = 0;
  DO("OUTP OFF");
  TEST_ASSERT_EQUAL(1, offAt);
  TEST_ASSERT_EQUAL(0, reg[R_ON]);
  TEST_ASSERT_FALSE(r.c.released || r.c.offPending());
  DO("SYST:LOC");
  now += 10000, dead = true, asked = offAt = 0;
  r.p.run("OUTP OFF");
  TEST_ASSERT_EQUAL(1, offAt);
  TEST_ASSERT_TRUE(r.p.failed && r.c.offPending());
}
void supply_gone() {
  Rig r;
  DO("OUTP ON");
  dead = true;
  now += 4000;
  REFUSED("VOLT 6", "-241,");
  r.p.run("OUTP OFF");
  TEST_ASSERT_EQUAL_STRING_LEN("-241,", r.p.errors().c_str(), 5);
  dead = false, r.run(1);
  TEST_ASSERT_EQUAL(0, reg[R_ON]);
}
void common_commands() {
  Rig r;
  ASK("*OPC?;SYST:ERR:COUN?;*TST?", "1;0;0\n");
  DO("*ESE 1;*CLS");
  ASK("*ESE?", "1\n");
  DO("OUTP:AUTO:TIME:STAT ON;:OUTP ON;*RST");
  ASK("OUTP?;OUTP:AUTO:TIME:STAT?", "0;0\n");
  r.p.run("NOPE");
  TEST_ASSERT_EQUAL_STRING_LEN("-113,", r.p.run("SYST:ERR?").c_str(), 5);
  ASK("SYST:ERR?", "0,\"No error\"\n");
  DO("");
}
static std::string again(const char *what, size_t size) {
  std::string line = what;
  while (line.size() + strlen(what) < size) line += std::string(";") + what;
  return line;
}
void a_long_line_does_not_hold_up_auto_off() {
  for (const char *what : {"VOLT 1;VOLT 2", "*SAV 1", "*RCL 1"}) {
    Rig r;
    reg[R_MEMORY + 4] = 100, reg[R_MEMORY + 5] = 100;
    DO("OUTP:AUTO:TIME 0.1;TIME:STAT ON;:OUTP ON");
    const unsigned long start = now;
    TEST_ASSERT_EQUAL_STRING("", r.p.run(again(what, 986) + ";:OUTP ON").c_str());
    TEST_ASSERT_LESS_THAN(9000, now - start);  // 6 s, and the command under way
    TEST_ASSERT_TRUE(r.p.failed || r.p.refused);
    TEST_ASSERT_EQUAL_STRING_LEN("-221,", r.p.errors().c_str(), 5);
    r.run(1);
    TEST_ASSERT_TRUE(!reg[R_ON] && onWrites == 1 && r.c.why == RULE_TIME);
    setUp();
  }
}
void a_waiting_off_ends_a_long_line() {
  for (const char *what : {"VOLT 1;VOLT 2", "*SAV 1", "*RCL 1"}) {
    Rig r;
    DO("OUTP ON");
    r.c.offWaits = true;  // came in while the line runs
    const unsigned long start = now;
    r.p.run(again(what, 986) + ";:OUTP ON");
    TEST_ASSERT_LESS_THAN(2000, now - start);
    TEST_ASSERT_TRUE(r.p.failed || r.p.refused);
    r.p.errors();
    DO("OUTP OFF");  // is never held up by itself
    TEST_ASSERT_TRUE(!reg[R_ON] && onWrites == 1);
    setUp();
  }
}
void a_long_line_lets_a_sequence_rest() {  // an Off step is no reason to skip anything
  Rig r;
  DO("SEQ:CLE;ADD HOLD,3,1,2;ADD OFF,60;RUN;:OUTP ON");
  DO(again("*SAV 1", 200).c_str());
  TEST_ASSERT_TRUE(r.c.resting && !reg[R_ON]);
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(settings);
  RUN_TEST(steps_of_10_mA);
  RUN_TEST(more_digits);
  RUN_TEST(unknown_models_are_left_alone);
  RUN_TEST(a_bad_part_stops_the_whole_line);
  RUN_TEST(a_bad_line_leaves_a_live_output_on);
  RUN_TEST(output_order);
  RUN_TEST(a_failure_stops_the_rest);
  RUN_TEST(readings);
  RUN_TEST(auto_off);
  RUN_TEST(sequence);
  RUN_TEST(sequence_step_by_step);
  RUN_TEST(thirty_steps);
  RUN_TEST(sequence_ends);
  RUN_TEST(sequence_with_off);
  RUN_TEST(sequence_stop_on_cc);
  RUN_TEST(waiting_sequence_beyond_new_limits);
  RUN_TEST(memories);
  RUN_TEST(keypad);
  RUN_TEST(a_command_connects);
  RUN_TEST(keypad_refused_while_guarding);
  RUN_TEST(nothing_goes_on_during_an_update);
  RUN_TEST(off_goes_first_while_the_keypad_is_unlocked);
  RUN_TEST(supply_gone);
  RUN_TEST(common_commands);
  RUN_TEST(a_long_line_does_not_hold_up_auto_off);
  RUN_TEST(a_waiting_off_ends_a_long_line);
  RUN_TEST(a_long_line_lets_a_sequence_rest);
  return UNITY_END();
}
