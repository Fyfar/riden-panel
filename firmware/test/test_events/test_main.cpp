// What the event log says, against a simulated supply: pio test -e native
#include <stdlib.h>
#include <string>
#include "../sim.h"
#include "../../src/scpi.h"

static Source client(Who who, uint8_t last) { return {uint32_t(192 | 168 << 8 | 1 << 16 | last << 24), who}; }
static const Source PAGE = client(BY_PANEL, 20), SCRIPT = client(BY_SCPI, 30);

struct Rig {
  Supply s;
  Control c{s};
  Scpi p{s, c, [](const Control &) {}};
  Events &e = c.events;
  Rig() { run(1); }
  void run(double seconds) {
    for (unsigned long end = now + seconds * 1000; now < end; now += 400) c.tick(), c.notice();
  }
  void tell(const Source &who, const char *line) {
    e.by = who;
    p.run(line);
    p.errors();
    e.by = Source();
  }
  const Event &last(uint32_t back = 0) const { return e.at(e.size() - 1 - back); }
  std::string kinds() const {  // as letters
    std::string all;
    for (uint32_t k = 0; k < e.size(); k++) all += char('a' + e.at(k).kind);
    return all;
  }
};
void tearDown() {}

static std::string of(std::initializer_list<EventKind> all) {
  std::string out;
  for (EventKind k : all) out += char('a' + k);
  return out;
}
#define KINDS(...) TEST_ASSERT_EQUAL_STRING(of({__VA_ARGS__}).c_str(), r.kinds().c_str())
#define BY(client, event) TEST_ASSERT_EQUAL(client.who, (event).who); TEST_ASSERT_EQUAL(client.ip, (event).ip)

void the_ring_keeps_the_newest() {
  Events e;
  for (int k = 0; k < 500; k++) e.add(PAGE, EV_REFUSED, k, 0, 0, "FOO");
  TEST_ASSERT_EQUAL(64, e.size());
  TEST_ASSERT_EQUAL(500 - 32, e.head().first);
  e.add(PAGE, EV_ON);  // the oldest goes with its text
  TEST_ASSERT_EQUAL(EV_REFUSED, e.at(0).kind);
  TEST_ASSERT_EQUAL(500 - 31, e.head().first);
  TEST_ASSERT_EQUAL(63, e.size());
  TEST_ASSERT_EQUAL(501, e.changes);
}
void repeats_are_counted() {
  Events e;
  for (int k = 0; k < 120; k++) now += 200, e.add(SCRIPT, EV_REFUSED, -113, 0, 0, "VOLTT 5");
  TEST_ASSERT_EQUAL(2, e.size());
  TEST_ASSERT_EQUAL(120, e.at(0).count);
  TEST_ASSERT_INT_WITHIN(1, 24, e.at(0).lasted);
  e.add(SCRIPT, EV_REFUSED, -113, 0, 0, "VOLTT 6");
  e.add(PAGE, EV_REFUSED, -113, 0, 0, "VOLTT 6");
  e.add(PAGE, EV_REFUSED, -222, 0, 0, "VOLTT 6");
  TEST_ASSERT_EQUAL(8, e.size());
  for (int k = 0; k < 70000; k++) e.add(PAGE, EV_SET, 0, k, 1);
  TEST_ASSERT_EQUAL(0xFFFF, e.at(8).count);
  TEST_ASSERT_EQUAL(69999 & 0xFFFF, e.at(8).a);
}
void texts_are_short_and_printable() {
  Events e;
  e.add(SCRIPT, EV_REFUSED, 0, 0, 0, "a\n\xC3\x01" "56789012345678901234567890");
  TEST_ASSERT_EQUAL_STRING_LEN("a???567890123456789", e.at(1).text, 19);
}
void who_switched() {
  Rig r;
  r.tell(PAGE, "OUTP ON"), r.run(3);
  BY(PAGE, r.last());
  TEST_ASSERT_EQUAL(500, r.last().a);  // what it is set to
  TEST_ASSERT_EQUAL(1000, r.last().b);
  r.tell(SCRIPT, "OUTP OFF"), r.run(3);
  BY(SCRIPT, r.last());
  reg[R_ON] = 1, r.run(10);
  BY(Source(), r.last());
  reg[R_ON] = 0, r.run(3);
  BY(Source(), r.last());
  TEST_ASSERT_EQUAL(NONE, r.last().value);
  KINDS(EV_ON, EV_OFF, EV_ON, EV_OFF);
}
void an_off_that_changed_nothing_is_forgotten() {
  Rig r;
  r.tell(PAGE, "OUTP OFF"), r.run(10);
  reg[R_ON] = 1, r.run(2), reg[R_ON] = 0, r.run(2);
  KINDS(EV_ON, EV_OFF);
  BY(Source(), r.last());
}
void an_off_that_takes_long() {
  Rig r;
  r.tell(PAGE, "OUTP ON"), r.run(3);
  dead = true, r.tell(SCRIPT, "OUTP OFF"), r.run(30);
  dead = false, r.run(5);
  TEST_ASSERT_EQUAL(0, reg[R_ON]);
  bool found = false;
  for (uint32_t k = 0; k < r.e.size(); k++)
    if (r.e.at(k).kind == EV_OFF) found = r.e.at(k).who == BY_SCPI;
  TEST_ASSERT_TRUE(found);
}
void auto_off_names_the_rule() {
  Rig r;
  r.c.setRule(BY_TIME, true, 0.1);
  r.tell(PAGE, "OUTP ON"), r.run(10);
  TEST_ASSERT_EQUAL(EV_OFF, r.last().kind);
  TEST_ASSERT_EQUAL(RULE_TIME, r.last().value);
  BY(Source(), r.last());
}
void keypad_while_disconnected() {
  Rig r;
  r.tell(PAGE, "SYST:LOC");
  BY(PAGE, r.last());
  reg[R_ON] = 1, r.run(20);
  r.tell(SCRIPT, "SYST:REM"), r.run(2);
  KINDS(EV_DISCONNECTED, EV_CONNECTED, EV_ON);
  BY(SCRIPT, r.last(1));
  BY(Source(), r.last());
}
void a_trip_has_code_and_temperature() {
  Rig r;
  r.tell(PAGE, "OUTP ON"), r.run(3);
  reg[R_ON] = 0, reg[R_PROTECT] = 4, reg[R_TEMP] = 71, r.run(5);
  KINDS(EV_ON, EV_TRIP);
  TEST_ASSERT_EQUAL(4 | 71 << 8, r.last().value);
  reg[R_PROTECT] = 0, r.run(1), reg[R_PROTECT] = 4, r.run(1);
  TEST_ASSERT_EQUAL(2, r.last().count);
}
void settings_have_a_client() {
  Rig r;
  for (int k = 1; k <= 100; k++) r.tell(SCRIPT, ("VOLT " + std::to_string(k / 10.0)).c_str());
  KINDS(EV_SET);
  TEST_ASSERT_EQUAL(100, r.last().count);
  TEST_ASSERT_EQUAL(1000, r.last().a);
  r.tell(PAGE, "VOLT:PROT 12;:CURR:PROT 2");
  TEST_ASSERT_EQUAL(EV_CUTOFFS, r.last().kind);
  TEST_ASSERT_EQUAL(1200, r.last().a);
  TEST_ASSERT_EQUAL(2000, r.last().b);
  r.tell(PAGE, "VOLT?;:MEAS:ALL?;:SYST:BEEP:STAT ON");
  KINDS(EV_SET, EV_CUTOFFS);
}
void a_sequence_is_two_events() {
  Rig r;
  r.tell(PAGE, "SEQ:CLE;ADD HOLD,5,1,3;ADD OFF,3;ADD RAMP,6,1,5;ADD OFF,3;ADD HOLD,5,1,3;RUN");
  r.run(2);
  KINDS();
  r.tell(PAGE, "OUTP ON"), r.run(30);
  KINDS(EV_ON, EV_SEQ_START, EV_SEQ_END, EV_OFF);
  TEST_ASSERT_EQUAL(5, r.last(2).value);
  TEST_ASSERT_EQUAL(FINISHED, r.last(1).value);
  TEST_ASSERT_EQUAL(FINISHED, r.last().value);
}
void a_sequence_ended_in_an_off_step() {
  Rig r;
  r.tell(PAGE, "SEQ:CLE;ADD HOLD,5,1,3;ADD OFF,60;RUN"), r.tell(PAGE, "OUTP ON"), r.run(10);
  TEST_ASSERT_TRUE(r.c.resting);
  r.tell(SCRIPT, "SEQ:STOP"), r.run(2);
  KINDS(EV_ON, EV_SEQ_START, EV_SEQ_END);
  BY(SCRIPT, r.last());
  r.tell(PAGE, "SEQ:RUN"), r.tell(PAGE, "OUTP ON"), r.run(10);
  reg[R_ON] = 1, r.run(2);  // the keypad
  KINDS(EV_ON, EV_SEQ_START, EV_SEQ_END, EV_ON, EV_SEQ_START, EV_ON, EV_SEQ_END);
  BY(Source(), r.last(1));
}
void a_sequence_stopped_by_cc() {
  Rig r;
  r.c.saved.stopOnCc = true;
  r.tell(PAGE, "SEQ:CLE;ADD HOLD,5,1,60;RUN"), r.tell(PAGE, "OUTP ON"), r.run(5);
  reg[R_CC] = 1, reg[R_I] = 1000, r.run(5);
  KINDS(EV_ON, EV_SEQ_START, EV_SEQ_END, EV_OFF);
  TEST_ASSERT_EQUAL(SEQUENCE_CC, r.last().value);
}
void wrong_and_failed_lines() {
  Rig r;
  r.tell(SCRIPT, "VOLTT 5");
  TEST_ASSERT_EQUAL(EV_REFUSED, r.last(1).kind);
  TEST_ASSERT_EQUAL(-113, r.last(1).value);
  BY(SCRIPT, r.last(1));
  TEST_ASSERT_EQUAL_STRING("VOLTT 5", r.last().text);
  r.tell(SCRIPT, "VOLT 99");
  TEST_ASSERT_EQUAL(-222, r.last(1).value);
  ignoreReg = R_VSET;
  r.tell(PAGE, "VOLT 7");
  TEST_ASSERT_EQUAL(EV_FAILED, r.last(1).kind);
  TEST_ASSERT_EQUAL(-240, r.last(1).value);
  r.p.run("FOO"), r.p.run("VOLT 99");  // the client still reads its own errors
  TEST_ASSERT_EQUAL_STRING_LEN("-113,", r.p.errors().c_str(), 5);
}
void failures_by_kind() {
  Rig r;
  TEST_ASSERT_GREATER_THAN(2, r.s.asked);
  badReplies = 1, replyDamaged = true, r.run(2);
  TEST_ASSERT_EQUAL(1, r.s.failed[Supply::DAMAGED]);
  badReplies = 1, replyDamaged = false, replyBytes = 5, r.run(2);
  TEST_ASSERT_EQUAL(1, r.s.failed[Supply::INCOMPLETE]);
  KINDS();
  badReplies = 3, r.run(4);
  KINDS(EV_COMM);
  TEST_ASSERT_EQUAL(Supply::INCOMPLETE, r.last().value);
  const uint32_t before = r.s.asked;
  TEST_ASSERT_FALSE(r.s.answers(7));
  TEST_ASSERT_EQUAL(before, r.s.asked);
  TEST_ASSERT_EQUAL(0, r.s.failed[Supply::NO_ANSWER]);
}
void a_silent_supply_is_two_events() {
  Rig r;
  dead = true, r.run(600);
  KINDS(EV_COMM, EV_SILENT);
  TEST_ASSERT_EQUAL(1, r.last().count);
  TEST_ASSERT_GREATER_THAN(100, r.s.failed[Supply::NO_ANSWER]);
  dead = false, r.run(3);
  KINDS(EV_COMM, EV_SILENT, EV_BACK);
}

void a_slow_start_is_no_silence() {
  Supply s;
  Control c{s};
  now = 5000, dead = true, c.tick(), c.notice();
  dead = false, c.tick(), c.notice();
  TEST_ASSERT_EQUAL(0, c.events.size());
}

// web/test/events.bin is what the page's own tests read. After a wanted change: EVENTS_BIN=write pio test -e native -f test_events
void the_page_reads_this_layout() {
  Events e;
  e.boot = 0x12345678;
  e.add(Source{0x40201234, NOBODY}, EV_START, 2, 28);
  now = 61000, e.add(PAGE, EV_ON, 0, 1200, 250);
  for (int k = 0; k < 120; k++) now += 200, e.add(SCRIPT, EV_REFUSED, -113, 0, 0, "<b>x</b> 5");
  e.add(Source(), EV_TRIP, 4 | 71 << 8, 1210, 90);
  now = 100000;
  const Events::Head h = e.head();
  const uint32_t counts[] = {5000, 4, 3, 2, 1};  // as http.cpp puts them in between
  uint8_t have[sizeof h + sizeof counts + 5 * sizeof(Event)], want[sizeof have];
  TEST_ASSERT_EQUAL(5, h.slots);
  memcpy(have, &h, sizeof h), memcpy(have + sizeof h, counts, sizeof counts);
  for (int k = 0; k < 5; k++) memcpy(have + sizeof h + sizeof counts + k * sizeof(Event), &e.at(k), sizeof(Event));
  if (getenv("EVENTS_BIN")) {
    FILE *f = fopen("web/test/events.bin", "wb");
    fwrite(have, 1, sizeof have, f), fclose(f);
  }
  FILE *f = fopen("web/test/events.bin", "rb");
  TEST_ASSERT_NOT_NULL_MESSAGE(f, "run from the project's folder");
  TEST_ASSERT_EQUAL(sizeof want, fread(want, 1, sizeof want, f));
  fclose(f);
  TEST_ASSERT_EQUAL_MEMORY(want, have, sizeof want);
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(the_ring_keeps_the_newest);
  RUN_TEST(repeats_are_counted);
  RUN_TEST(texts_are_short_and_printable);
  RUN_TEST(who_switched);
  RUN_TEST(an_off_that_changed_nothing_is_forgotten);
  RUN_TEST(an_off_that_takes_long);
  RUN_TEST(auto_off_names_the_rule);
  RUN_TEST(keypad_while_disconnected);
  RUN_TEST(a_trip_has_code_and_temperature);
  RUN_TEST(settings_have_a_client);
  RUN_TEST(a_sequence_is_two_events);
  RUN_TEST(a_sequence_ended_in_an_off_step);
  RUN_TEST(a_sequence_stopped_by_cc);
  RUN_TEST(wrong_and_failed_lines);
  RUN_TEST(failures_by_kind);
  RUN_TEST(a_silent_supply_is_two_events);
  RUN_TEST(a_slow_start_is_no_silence);
  RUN_TEST(the_page_reads_this_layout);
  return UNITY_END();
}
