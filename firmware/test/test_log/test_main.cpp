// The log in flash, against a simulated supply and chip: pio test -e native
#include <math.h>
#include <stdlib.h>
#include <algorithm>
#include <string>
#include <vector>
#include "../sim.h"
#include "../../src/log.h"

void tearDown() { TEST_ASSERT_FALSE(flashOutside); }

struct Rig {
  Supply s;
  Control c{s};
  Log log{s, c};
  uint32_t t = 0;  // readings so far
  bool silent = false;
  void (*each)(Rig &) = nullptr;
  Rig() {
    s.regs[R_ID] = 60066, s.regs[R_VSET] = 500, s.regs[R_ISET] = 1000;
    reading(1000, 0);
    log.begin();
  }
  void reading(uint16_t v, uint16_t i) {
    s.regs[R_V] = v, s.regs[R_I] = i, s.regs[R_P] = lround(v * i / 1000.0) >> 16, s.regs[R_P + 1] = lround(v * i / 1000.0);
    s.lastOk = stamp();
  }
  // The main loop, with two readings a second.
  void run(double seconds, bool busy = false) {
    for (uint32_t k = 0; k < seconds * 2; k++) {
      now += 500;
      if (!silent) reading(1000 + t % 7, t % 6000), t++;
      if (each) each(*this);
      log.watch();
      log.save(busy);
    }
  }
};

// Reads a log as the page does.
struct Read {
  std::vector<LogSlot> rows, events;
  LogHead first{};
  int damaged = 0, holes = 0;
  Read(const Log &log, uint32_t id) {
    std::vector<std::pair<uint32_t, uint32_t>> parts;  // seq, sector
    for (uint32_t n = 0; n < LOG_SECTORS; n++) {
      LogHead h = head(log, n);
      if (h.seq && h.seq - h.nth == id) parts.push_back({h.seq, n});
    }
    std::sort(parts.begin(), parts.end());
    for (auto &p : parts) {
      LogHead h = head(log, p.second);
      if (!h.nth) first = h;
      if (h.rows < rows.size()) damaged++;
      while (rows.size() < h.rows) rows.push_back(LogSlot()), holes++;
      for (uint32_t k = 0; k < Log::SLOTS; k++) {
        LogSlot x;
        log.read(p.second, sizeof(LogHead) + k * 16, reinterpret_cast<uint8_t *>(&x), 16);
        if (x.kind == 0xFF) break;
        LogSlot y = x;
        y.sum = 0;
        if (x.sum != uint8_t(crc16(reinterpret_cast<uint8_t *>(&y), 16))) { damaged++; continue; }
        (x.kind & 0x80 ? events : rows).push_back(x);
      }
    }
  }
  static LogHead head(const Log &log, uint32_t n) {
    LogHead h;
    log.read(n, 0, reinterpret_cast<uint8_t *>(&h), sizeof h);
    if (h.magic != 0x32474C52 || h.sum != crc16(reinterpret_cast<uint8_t *>(&h.seq), sizeof h - 8)) h.seq = 0;
    return h;
  }
  std::string kinds() const {
    static const char *const NAME[] = {"", "on", "off", "trip", "set", "step", "silent", "keypad", "back", "mark", "dropped", "end", "cc", "cv", "name"};
    std::string out;
    for (auto &e : events) out += std::string(out.empty() ? "" : " ") + NAME[e.kind & 0x7F] + (e.event.value && e.kind != (0x80 | E_NAME) ? std::to_string(e.event.value) : "");
    return out;
  }
};
#define KINDS(want) TEST_ASSERT_EQUAL_STRING(want, Read(r.log, r.log.id).kinds().c_str())

void simulated_flash_behaves() {
  uint32_t a = 0x0F0F0F0F, b = 0xFFFF0000, x;
  TEST_ASSERT_TRUE(flashWrite(LOG_AT, &a, 4) && flashWrite(LOG_AT, &b, 4) && flashRead(LOG_AT, &x, 4));
  TEST_ASSERT_EQUAL_HEX32(a & b, x);
  TEST_ASSERT_FALSE(flashWrite(LOG_AT - 4, &a, 4) || flashErase(LOG_AT + sizeof flashBytes) || !flashOutside);
  flashOutside = false;
  flashCut = flashOps + 1;
  bool cut = false;
  try { flashErase(LOG_AT + 4096); } catch (PowerCut &) { cut = true; }
  TEST_ASSERT_TRUE(cut);
}
void nothing_is_written_without_a_log() {
  Rig r;
  r.run(3600);
  TEST_ASSERT_FALSE(r.log.mark());
  r.log.stop(END_USER), r.log.finish(), r.run(100);
  TEST_ASSERT_EQUAL(0, flashOps);
  flashChip = 1 << 20;
  TEST_ASSERT_EQUAL_STRING("logging needs a board with 4 MB of flash", r.log.start(1, 9, false));
  flashChip = 4 << 20;
  TEST_ASSERT_TRUE(*r.log.start(0, 9, false) && *r.log.start(3601, 9, false));
  r.c.updating = true;
  TEST_ASSERT_TRUE(*r.log.start(1, 9, false));
  r.run(100);
  TEST_ASSERT_EQUAL(0, flashOps);
  r.c.updating = false;
  TEST_ASSERT_EQUAL_STRING("", r.log.start(1, 9, false));
  TEST_ASSERT_TRUE(*r.log.start(1, 9, false));
  r.run(30), r.log.stop(END_USER), r.run(5);
  int after = flashOps;
  r.run(3600);
  TEST_ASSERT_EQUAL(after, flashOps);
}
void rows_hold_what_was_measured() {
  Rig r;
  r.s.regs[R_ON] = 1;
  r.log.start(60, 1234567, false);
  r.each = [](Rig &q) { if (q.t == 31) q.reading(620, 5999); q.s.regs[R_CC] = q.t >= 100; };
  r.run(300);
  Read x(r.log, r.log.id);  // the last ones are still in memory
  TEST_ASSERT_EQUAL(5, x.rows.size());
  TEST_ASSERT_EQUAL(1234567, x.first.start);
  TEST_ASSERT_EQUAL(60, x.first.every);
  auto &a = x.rows[0].row;
  TEST_ASSERT_EQUAL(620, a.vmin);
  TEST_ASSERT_EQUAL(1006, a.vmax);
  TEST_ASSERT_EQUAL(5999, a.imax);
  TEST_ASSERT_INT_WITHIN(1, (119 * 120 / 2 - 30 + 5999) / 120, a.iavg);
  TEST_ASSERT_EQUAL(119, a.i);
  TEST_ASSERT_EQUAL(1000 + 119 % 7, a.v);
  TEST_ASSERT_EQUAL(L_ON | L_CC, x.rows[0].kind);
  TEST_ASSERT_EQUAL_STRING("cc", x.kinds().c_str());  // to the second, with the reading at that time
  TEST_ASSERT_INT_WITHIN(1, 50, x.events[0].event.at);
  TEST_ASSERT_INT_WITHIN(2, 100, x.events[0].event.i);
  TEST_ASSERT_EQUAL(L_ON | L_CC, x.rows[1].kind);
}
void large_supplies_count_in_10_mA() {
  Rig r;
  r.s.regs[R_ID] = 60301, r.s.regs[R_ON] = 1;
  r.each = [](Rig &q) { q.reading(5000, 28500); };
  r.log.start(3600, 9, false);
  r.run(7300);
  Read x(r.log, r.log.id);
  TEST_ASSERT_EQUAL(10, x.first.unit);
  TEST_ASSERT_EQUAL(2, x.rows.size());
  auto &a = x.rows[0].row;
  TEST_ASSERT_EQUAL(2850, a.i);
  TEST_ASSERT_EQUAL(2850, a.iavg);
  TEST_ASSERT_EQUAL(14250, a.pavg);
  Rig q;
  q.s.regs[R_ID] = 60126;
  TEST_ASSERT_TRUE(*q.log.start(1, 9, false));
}
void a_row_cut_short_does_not_reach_the_next_log() {
  Rig r;
  r.log.start(60, 9, false);
  r.run(50);
  r.log.stop(END_USER);
  r.run(5);
  TEST_ASSERT_FALSE(r.log.running());
  r.log.start(1, 10, false);
  r.run(3);
  LogSlot a = Read(r.log, r.log.id).rows[0];
  TEST_ASSERT_TRUE(a.row.imin <= a.row.iavg && a.row.iavg <= a.row.imax);
}
void silence_becomes_rows_without_a_reading() {
  Rig r;
  r.log.start(1, 9, false);
  r.run(10), r.silent = true, r.run(20), r.silent = false, r.run(10);
  r.c.released = true, r.run(5), r.c.released = false, r.run(5);
  Read x(r.log, r.log.id);
  TEST_ASSERT_EQUAL(50, x.rows.size());
  int none = 0, keypad = 0;
  for (auto &q : x.rows) none += q.kind == L_NONE, keypad += q.kind == (L_NONE | L_KEYPAD);
  TEST_ASSERT_INT_WITHIN(1, 20, none);
  TEST_ASSERT_INT_WITHIN(1, 5, keypad);
  KINDS("silent back keypad back");
  Rig q;
  q.log.start(3600, 9, false);
  q.run(7201);
  TEST_ASSERT_EQUAL(2, Read(q.log, q.log.id).rows.size());
}
void events() {
  Rig r;
  r.log.start(1, 9, false);
  r.run(2), r.s.regs[R_ON] = 1, r.run(1);
  r.s.regs[R_CC] = 1, r.run(.5), r.s.regs[R_CC] = 0, r.run(.5);
  r.s.regs[R_VSET] = 600, r.run(2);
  r.c.step = 0, r.s.regs[R_VSET] = 700, r.run(2), r.c.step = 1, r.run(2), r.c.step = -1;
  r.log.mark(), r.log.mark();
  r.c.why = RULE_CHARGE, r.s.regs[R_ON] = 0, r.run(2);
  r.s.regs[R_ON] = 1, r.run(2), r.s.regs[R_ON] = 0, r.s.regs[R_PROTECT] = 2, r.run(2);
  r.log.stop(END_USER), r.run(5);
  KINDS("on cc cv set step1 step2 mark1 mark2 off2 on trip2 end1");
  Read x(r.log, r.log.id);
  TEST_ASSERT_EQUAL(600, x.events[3].event.vset);
  TEST_ASSERT_INT_WITHIN(1, 4, x.events[3].event.at);
  TEST_ASSERT_EQUAL(0, onWrites);
}
void a_flood_of_events_is_limited() {
  Rig r;
  r.s.regs[R_ON] = 1;
  r.log.start(1, 9, false);
  r.each = [](Rig &q) { q.s.regs[R_VSET] = 500 + q.t % 2; };
  r.run(1000);
  r.each = nullptr;
  r.s.regs[R_ON] = 0, r.run(60);
  Read x(r.log, r.log.id);
  TEST_ASSERT_LESS_THAN(1100, x.events.size());
  TEST_ASSERT_EQUAL(1060, x.rows.size());
  std::string all = x.kinds();
  TEST_ASSERT_TRUE(all.find("dropped") != std::string::npos && all.find("off") != std::string::npos);
}
void ends_with_the_output_if_asked() {
  Rig r;
  r.log.start(1, 9, true);
  r.run(20);
  TEST_ASSERT_TRUE(r.log.running());
  r.s.regs[R_ON] = 1, r.run(20), r.s.regs[R_ON] = 0, r.run(20);
  TEST_ASSERT_FALSE(r.log.running());
  TEST_ASSERT_EQUAL(END_OUTPUT, r.log.ended);
  KINDS("on off end2");
}
void an_off_step_does_not_end_it() {
  Rig r;
  r.s.regs[R_ON] = 1;
  r.log.start(1, 9, true);
  r.run(5), r.s.regs[R_ON] = 0, r.c.resting = true, r.run(20);
  TEST_ASSERT_TRUE(r.log.running());
  r.c.resting = false, r.run(5);  // but the end of the sequence does
  TEST_ASSERT_EQUAL(END_OUTPUT, r.log.ended);
}
void ends_when_full_and_never_erases_twice() {
  Rig r;
  r.log.start(1, 9, false);
  r.run(70000);
  TEST_ASSERT_FALSE(r.log.running());
  TEST_ASSERT_EQUAL(END_FULL, r.log.ended);
  for (int n : flashErased) TEST_ASSERT_EQUAL(1, n);
  Read x(r.log, r.log.id);
  TEST_ASSERT_EQUAL(0, x.damaged + x.holes);
  TEST_ASSERT_INT_WITHIN(3, LOG_SECTORS * Log::SLOTS, x.rows.size());
  KINDS("end3");
  for (size_t k = 1; k < x.rows.size(); k++) TEST_ASSERT_EQUAL((k * 2 + 6000 - x.rows[0].row.imin % 1) % 6000 / 2, x.rows[k].row.imin / 2);
}
void a_new_log_takes_the_place_of_the_oldest() {
  Rig r;
  uint32_t ids[4];
  for (uint32_t &id : ids) {
    r.log.start(1, 9, false), r.run(25000);
    id = r.log.id;
    r.log.stop(END_USER), r.run(5);
  }
  TEST_ASSERT_LESS_THAN(25000, Read(r.log, ids[0]).rows.size() - Read(r.log, ids[0]).holes);
  TEST_ASSERT_EQUAL(25000, Read(r.log, ids[2]).rows.size());
  Rig again;  // after a restart
  TEST_ASSERT_FALSE(again.log.running());
  TEST_ASSERT_EQUAL(25000, Read(again.log, ids[3]).rows.size());
  again.log.start(1, 9, false);
  TEST_ASSERT_GREATER_THAN(ids[3], again.log.id);
  again.run(100);
  TEST_ASSERT_EQUAL(25000, Read(again.log, ids[3]).rows.size());
}
void foreign_data_is_free_space() {
  for (size_t k = 0; k < sizeof flashBytes; k++) flashBytes[k] = k * 7 + (k >> 9);
  Rig r;
  r.log.start(1, 9, false), r.run(600);
  Read x(r.log, r.log.id);
  TEST_ASSERT_EQUAL(1, r.log.id);
  TEST_ASSERT_EQUAL(600, x.rows.size());
}
void bad_sectors() {
  flashBad = [](uint32_t n) { return n % 5 == 1; };
  Rig r;
  r.log.start(1, 9, false), r.run(5000);
  Read x(r.log, r.log.id);
  TEST_ASSERT_TRUE(r.log.running());
  TEST_ASSERT_EQUAL(5000, x.rows.size());
  TEST_ASSERT_EQUAL(0, x.damaged + x.holes);
  flashBad = [](uint32_t) { return true; };
  r.s.regs[R_ON] = 1;
  r.run(600);
  TEST_ASSERT_FALSE(r.log.running());
  TEST_ASSERT_EQUAL(END_FLASH, r.log.ended);
  TEST_ASSERT_EQUAL(1, r.s.regs[R_ON]);
  TEST_ASSERT_EQUAL(0, onWrites);
}
void waits_while_something_more_important_does() {
  Rig r;
  r.log.start(1, 9, false);
  r.run(10, true);
  TEST_ASSERT_EQUAL(0, flashOps);
  r.run(600, true);  // but not until rows are lost
  TEST_ASSERT_EQUAL(610, Read(r.log, r.log.id).rows.size());
}
void an_update_saves_everything_first() {
  Rig r;
  r.log.start(1, 9, false), r.run(300.5);
  r.log.stop(END_UPDATE), r.log.finish();
  TEST_ASSERT_FALSE(r.log.running());
  Rig after;
  TEST_ASSERT_EQUAL(300, Read(after.log, r.log.id).rows.size());
  TEST_ASSERT_EQUAL_STRING("end4", Read(after.log, r.log.id).kinds().c_str());
}
void damaged_slots_are_noticed() {
  Rig r;
  r.log.start(1, 9, false), r.run(100), r.log.stop(END_USER), r.run(5);
  flashBytes[32 + 16 * 50 + 6] ^= 1;
  TEST_ASSERT_EQUAL(1, Read(r.log, r.log.id).damaged);
  flashBytes[9] ^= 1;
  TEST_ASSERT_EQUAL(0, Read(r.log, r.log.id).rows.size());
}
void power_cut_at_every_change() {
  std::vector<uint8_t> old;
  uint32_t oldId, last = 0;
  {
    Rig r;
    r.log.start(1, 9, false), r.run(63000), r.log.stop(END_USER), r.run(5);
    oldId = r.log.id;
    old.assign(flashBytes, flashBytes + sizeof flashBytes);
  }
  const int before = flashOps;
  for (int cut = 1;; cut++) {
    memcpy(flashBytes, old.data(), old.size());
    flashOps = before, flashCut = before + cut;
    now = 5000;
    Rig r;
    r.log.start(1, 77, false);
    TEST_ASSERT_GREATER_THAN(oldId, r.log.id);
    bool off = false;
    try { r.run(700); } catch (PowerCut &) { off = true; }
    if (!off) break;
    last = cut;
    flashCut = 0;
    Rig after;
    TEST_ASSERT_FALSE(after.log.running());
    Read x(after.log, r.log.id);
    TEST_ASSERT_LESS_OR_EQUAL(1, x.damaged);  // only the row being written
    TEST_ASSERT_EQUAL(0, x.holes);
    TEST_ASSERT_LESS_OR_EQUAL(60, r.log.rows - x.rows.size());
    for (size_t k = 1; k < x.rows.size(); k++) TEST_ASSERT_EQUAL(x.rows[k - 1].row.imin + 2, x.rows[k].row.imin);
    after.log.start(1, 78, false), after.run(20);  // and it goes on from there
    TEST_ASSERT_EQUAL(20, Read(after.log, after.log.id).rows.size());
  }
  TEST_ASSERT_GREATER_THAN(40, last);
}

static std::string nameOf(const Log &log, uint32_t id) {
  std::string out;
  for (auto &e : Read(log, id).events)
    if (e.kind == (0x80 | E_NAME)) out += std::string(e.name, strnlen(e.name, sizeof e.name));
  return out;
}
void a_log_can_have_a_name() {
  Rig r;
  const char *longest = "Battery 3, second discharge.";
  TEST_ASSERT_EQUAL(28, strlen(longest));
  TEST_ASSERT_TRUE(*r.log.start(1, 9, false, "Battery 3, second discharge.."));
  TEST_ASSERT_TRUE(*r.log.start(1, 9, false, "two\nlines"));
  TEST_ASSERT_FALSE(r.log.running());
  r.log.onSlot = [](const LogSlot &slot, uint32_t) { TEST_ASSERT_NOT_EQUAL(0x80 | E_NAME, slot.kind); };  // not for MQTT
  flashBad = [](uint32_t n) { return n == 0; };  // the first sector fails, so the name goes to the next
  for (const char *name : {longest, "LED \xC3\xA9", "", "exactly 14 lon"}) {
    TEST_ASSERT_EQUAL_STRING("", r.log.start(1, 9, false, name));
    r.run(20);
    TEST_ASSERT_EQUAL_STRING(name, nameOf(r.log, r.log.id).c_str());  // before it is in flash
    r.log.stop(END_USER), r.run(5);
    Rig again;
    TEST_ASSERT_EQUAL_STRING(name, nameOf(again.log, r.log.id).c_str());
    Read x(again.log, r.log.id);
    TEST_ASSERT_EQUAL(20, x.rows.size());
    TEST_ASSERT_EQUAL(0, x.damaged);
  }
}

static int erased() {
  int all = 0;
  for (int n : flashErased) all += n;
  return all;
}
static bool exists(const Log &log, uint32_t id) { return Read(log, id).first.seq; }
static uint32_t shortLog(Rig &r, double seconds = 3) {
  r.log.start(1, 9, false), r.run(seconds), r.log.stop(END_USER), r.run(3);
  return r.log.id;
}
void deleting_erases_nothing() {
  Rig r;
  uint32_t a = shortLog(r, 3000), b = shortLog(r), c = shortLog(r);
  int before = erased();
  r.log.remove(b), r.run(2);
  TEST_ASSERT_TRUE(exists(r.log, a) && !exists(r.log, b) && exists(r.log, c));
  r.log.remove(a), r.log.remove(c), r.run(2);  // the second doesn't cancel the first
  TEST_ASSERT_FALSE(exists(r.log, a) || exists(r.log, c));
  int ops = flashOps;
  r.log.remove(a), r.log.remove(12345), r.log.remove(0), r.run(5);
  TEST_ASSERT_EQUAL(ops, flashOps);  // nothing left to mark
  TEST_ASSERT_EQUAL(before, erased());
}
void starting_and_deleting_wears_all_sectors_alike() {
  for (int k = 0; k < 1000; k++) {
    Rig r;  // a restart each time
    shortLog(r);
    r.log.remove(k % 7 ? r.log.id : 0), r.run(2);
    TEST_ASSERT_FALSE(exists(r.log, r.log.id));
  }
  for (int n : flashErased) TEST_ASSERT_EQUAL(4, n);
}
void the_running_log_is_not_deleted() {
  Rig r;
  shortLog(r, 70000);  // the whole ring
  r.log.start(1, 9, false), r.run(10);
  int before = erased();
  r.log.remove(0);
  r.run(600), r.log.remove(r.log.id), r.run(600), r.log.stop(END_USER), r.run(5);
  Read x(r.log, r.log.id);
  TEST_ASSERT_EQUAL(1210, x.rows.size());
  TEST_ASSERT_EQUAL(0, x.damaged + x.holes);
  for (uint32_t n = 0; n < LOG_SECTORS; n++) {
    LogHead h = Read::head(r.log, n);
    TEST_ASSERT_TRUE(!h.seq || h.seq - h.nth == r.log.id);
  }
  TEST_ASSERT_INT_WITHIN(4, before + 3, erased());
}
void deleting_waits_and_survives_a_power_cut() {
  Rig r;
  uint32_t id = shortLog(r, 63000);
  int ops = flashOps;
  r.log.remove(id), r.run(5, true);
  TEST_ASSERT_EQUAL(ops, flashOps);  // something more important waited
  r.run(1);
  TEST_ASSERT_TRUE(flashOps > ops && flashOps - ops <= 50);  // two steps
  flashCut = flashOps + 30;
  bool off = false;
  try { r.run(20); } catch (PowerCut &) { off = true; }
  flashCut = 0;
  TEST_ASSERT_TRUE(off);
  Rig after;
  TEST_ASSERT_TRUE(exists(after.log, id) || !Read(after.log, id).rows.empty());
  after.log.remove(id), after.run(10);
  TEST_ASSERT_TRUE(Read(after.log, id).rows.empty());
  after.log.start(1, 9, false), after.run(20);
  TEST_ASSERT_GREATER_THAN(id, after.log.id);
  TEST_ASSERT_EQUAL(20, Read(after.log, after.log.id).rows.size());
}

// Whoever listens gets what the log holds, once and in order.
static std::vector<std::pair<uint32_t, LogSlot>> heard;
void a_listener_hears_every_slot() {
  Rig r;
  heard.clear();
  r.log.onSlot = [](const LogSlot &slot, uint32_t row) { heard.push_back({row, slot}); };
  r.run(10);
  TEST_ASSERT_EQUAL(0, heard.size());
  r.log.start(1, 9, false);
  r.run(100), r.s.regs[R_ON] = 1, r.run(300), r.log.mark(), r.silent = true, r.run(20), r.silent = false, r.run(100);
  r.log.stop(END_USER), r.run(5);
  Read x(r.log, r.log.id);
  size_t rows = 0, events = 0;
  for (auto &h : heard) {
    bool isEvent = h.second.kind & 0x80;
    LogSlot &want = isEvent ? x.events[events++] : x.rows[rows];
    if (!isEvent) TEST_ASSERT_EQUAL(rows++, h.first);
    TEST_ASSERT_EQUAL_MEMORY(&want, &h.second, sizeof want);
  }
  TEST_ASSERT_EQUAL(x.rows.size(), rows);
  TEST_ASSERT_EQUAL(x.events.size() - 1, events);  // all but the end, which the listener finds out itself
  LogSlot end = r.log.slotNow(E_END, r.log.ended);
  TEST_ASSERT_EQUAL(0x80 | E_END, end.kind);
  TEST_ASSERT_EQUAL(END_USER, end.event.value);
}

// A log that was asked for with the sequence, with the real rules. The steps: 5 V, off, 12 V, 3 s each.
struct Run {
  Supply s;
  Control c{s};
  Log log{s, c};
  Run() {
    c.seq.count = 3;
    for (int k = 0; k < 3; k++) c.seq.step[k] = k == 1 ? Step::rest(3) : Step::hold(k ? 12 : 5, 1, 3);
    log.begin(), run(2);
  }
  void run(double seconds) {
    for (unsigned long end = now + seconds * 1000; now < end; now += 400) c.tick(), log.watch(), log.save(c.offPending());
  }
  void press(int on) {
    int32_t want[FIELDS];
    for (auto &w : want) w = -1;
    want[ON] = on;
    c.change(want);
  }
  void ask(uint32_t every = 1) { TEST_ASSERT_EQUAL_STRING("", log.startWithSequence(every, 1000, "both")); }
};
void a_log_starts_and_ends_with_the_sequence() {
  for (End end : {ONCE, STAY_ON}) {
    setUp();
    Run r;
    TEST_ASSERT_TRUE(*r.log.startWithSequence(1, 1000));  // there is no sequence
    r.c.runSequence(end);
    TEST_ASSERT_TRUE(*r.log.startWithSequence(0, 1000) && *r.log.startWithSequence(1, 1000, "12345678901234567890123456789"));
    r.ask(), r.run(100);
    TEST_ASSERT_EQUAL(1, r.log.waits());
    TEST_ASSERT_TRUE(!r.log.running() && !flashOps);
    r.press(1), r.run(5);
    TEST_ASSERT_TRUE(r.log.running() && !r.log.waits());
    TEST_ASSERT_UINT32_WITHIN(2, 1101, r.log.startTime);
    r.run(25);
    TEST_ASSERT_FALSE(r.log.running());
    TEST_ASSERT_EQUAL(END_SEQUENCE, r.log.ended);
    TEST_ASSERT_EQUAL(end == STAY_ON, reg[R_ON]);
    TEST_ASSERT_EQUAL_STRING("both", nameOf(r.log, r.log.id).c_str());
    Read x(r.log, r.log.id);
    TEST_ASSERT_UINT32_WITHIN(3, 11, x.rows.size());  // three steps and what switching takes
    TEST_ASSERT_EQUAL_STRING(end == STAY_ON ? "name off step2 on step3 end6" : "name off step2 on step3 off4 end6", x.kinds().c_str());
    uint32_t id = r.log.id;
    r.run(30);
    TEST_ASSERT_EQUAL(id, r.log.id);
  }
}
void a_log_asked_for_during_the_sequence_starts_at_once() {
  Run r;
  r.press(1), r.c.runSequence(LOOP), r.run(2), r.ask();
  TEST_ASSERT_TRUE(r.log.running() && !r.log.waits());
  TEST_ASSERT_EQUAL(1000, r.log.startTime);
  r.run(60);
  TEST_ASSERT_TRUE(r.log.running());
  while (r.c.step) r.run(.4);  // with the output on
  r.c.stopSequence(), r.c.runSequence(ONCE), r.ask();  // at once, while the last one is still being saved
  r.run(4);
  TEST_ASSERT_TRUE(r.log.running());
  TEST_ASSERT_EQUAL(2, r.log.id);
  r.c.runSequence(ONCE), r.run(3);  // again, without a log. It was in its Off step, so it waits
  TEST_ASSERT_TRUE(!r.log.running() && !r.log.waits() && r.c.armed);
}
void a_waiting_log_goes_with_its_sequence() {
  for (int how = 0; how < 5; how++) {
    setUp();
    Run r;
    r.c.runSequence(ONCE), r.ask();
    if (how == 0) r.c.stopSequence();
    if (how == 1) r.press(0);
    if (how == 2) r.c.runSequence(ONCE);
    if (how == 3) r.c.stopSequence(), r.c.runSequence(ONCE);  // both before anybody looks
    if (how == 4) reg[R_ON] = 1;                              // on by the supply itself, which cancels the sequence
    r.run(2);
    TEST_ASSERT_EQUAL_MESSAGE(0, r.log.waits(), std::to_string(how).c_str());
    if (how < 4) r.press(1);
    r.run(30);
    TEST_ASSERT_TRUE(!r.log.running() && !r.log.id && !flashOps);
  }
}
void a_log_by_hand_replaces_the_waiting_one() {
  Run r;
  r.c.runSequence(ONCE), r.ask(), r.log.start(1, 9, false), r.run(3);
  TEST_ASSERT_TRUE(*r.log.startWithSequence(1, 1000));
  r.press(1), r.run(60);
  TEST_ASSERT_TRUE(r.log.running() && !r.log.waits());  // and doesn't end with the sequence
  TEST_ASSERT_EQUAL(9, r.log.startTime);
  r.log.stop(END_USER), r.run(3), r.c.runSequence(ONCE), r.press(1), r.run(3);
  TEST_ASSERT_FALSE(r.log.running());
}
void a_log_with_a_sequence_waits_for_the_output_to_be_off() {
  Run r;
  r.c.runSequence(ONCE), r.ask(), r.press(1), r.run(2);
  ignoreReg = R_ON, r.c.off(NONE), r.run(20);
  TEST_ASSERT_TRUE(r.c.step == -1 && reg[R_ON] && r.log.running());
  ignoreReg = -1, r.run(5);
  TEST_ASSERT_EQUAL(0, reg[R_ON]);
  TEST_ASSERT_EQUAL(END_SEQUENCE, r.log.ended);
  std::string all = Read(r.log, r.log.id).kinds();
  TEST_ASSERT_EQUAL_STRING("off end6", all.substr(all.size() - 8).c_str());
}
void a_log_that_fails_leaves_the_sequence_alone() {
  Run r;
  flashBad = [](uint32_t) { return true; };
  r.c.runSequence(ONCE), r.ask(), r.press(1), r.run(6);
  TEST_ASSERT_TRUE(!r.log.running() && r.c.step >= 0);
  TEST_ASSERT_EQUAL(END_FLASH, r.log.ended);
  r.run(20);
  TEST_ASSERT_EQUAL(FINISHED, r.c.why);
}

void a_ramp_is_one_event() {
  Run r;
  r.c.seq.count = 2, r.c.seq.step[0] = Step::hold(5, 1, 3), r.c.seq.step[1] = Step::ramp(12, 2, 600);
  r.c.runSequence(STAY_ON), r.ask(), r.press(1);
  while (r.c.step < 1) r.run(.4);
  for (int k = 0; k < 400; k++) reg[R_CC] = k % 2, r.run(.8);  // as it reports while the voltage rises
  reg[R_CC] = 0, r.run(400);
  TEST_ASSERT_FALSE(r.log.running());
  TEST_ASSERT_EQUAL_STRING("name step2 end6", Read(r.log, r.log.id).kinds().substr(0, 99).c_str());
  r.log.start(1, 9, false), r.c.runSequence(LOOP), r.run(30);
  int32_t want[FIELDS];
  for (auto &w : want) w = -1;
  want[VSET] = 700, r.c.change(want), r.run(3);  // but a change by hand in the middle is
  std::string all = Read(r.log, r.log.id).kinds();
  TEST_ASSERT_EQUAL_STRING("step2 set", all.substr(all.size() - 9).c_str());
  setUp();
  Run q;
  q.c.seq.count = 1, q.c.seq.step[0] = Step::ramp(12, 1, 10);
  q.c.runSequence(LOOP), q.ask(), q.press(1), q.run(25), q.log.stop(END_USER), q.run(3);
  TEST_ASSERT_EQUAL_STRING("name step1 step1 end1", Read(q.log, q.log.id).kinds().c_str());  // rounds 2 and 3, each falls back to 0 V
}

// When the output and the voltage change while the real rules run, with a log every so many seconds or without one.
static std::string timeline(int what, uint32_t every) {
  setUp();
  Supply s;
  Control c{s};
  Log log{s, c};
  std::string out;
  uint16_t on = 0, v = 0;
  auto run = [&](double seconds) {
    for (unsigned long end = now + seconds * 1000; now < end; now += 400) {
      c.tick();
      log.watch(), log.save(c.offPending());
      if (reg[R_ON] != on || reg[R_VSET] != v) out += std::to_string(now) + ":" + std::to_string(on = reg[R_ON]) + "," + std::to_string(v = reg[R_VSET]) + " ";
    }
  };
  int32_t press[FIELDS];
  for (auto &w : press) w = -1;
  press[ON] = 1;
  run(2);
  if (every) log.start(every, 9, false);
  if (what == 0) c.setRule(BY_TIME, true, 2);
  if (what == 1) c.setRule(BY_CURRENT, true, 0.8);
  if (what == 2) c.runSequence(LOOP);
  c.change(press);
  run(100);
  if (what == 3) dead = true, run(20), dead = false;
  run(100);
  TEST_ASSERT_EQUAL(1, onWrites);
  TEST_ASSERT_TRUE(!every || flashOps > 1);
  return out;
}
void rules_act_at_the_same_time_with_a_log() {
  for (int what = 0; what < 4; what++) {
    std::string without = timeline(what, 0);
    TEST_ASSERT_GREATER_THAN(20, without.size());
    TEST_ASSERT_EQUAL_STRING(without.c_str(), timeline(what, 1).c_str());
    TEST_ASSERT_EQUAL_STRING(without.c_str(), timeline(what, 60).c_str());
  }
}

// web/test/log.bin is what the page's own tests read. After a wanted change: LOG_BIN=write pio test -e native -f test_log
void the_page_reads_this_layout() {
  Rig r;
  r.log.start(10, 1767100000, false);
  r.run(100), r.s.regs[R_ON] = 1, r.run(300), r.s.regs[R_CC] = 1, r.run(200), r.s.regs[R_CC] = 0;
  r.s.regs[R_VSET] = 1200, r.run(100), r.log.mark(), r.run(100);
  r.silent = true, r.run(60), r.silent = false, r.run(1500);
  r.s.regs[R_ON] = 0, r.c.why = RULE_CHARGE, r.run(400), r.log.stop(END_USER), r.run(5);
  static uint8_t want[2 * 4096];
  if (getenv("LOG_BIN")) {
    FILE *f = fopen("web/test/log.bin", "wb");
    fwrite(flashBytes, 1, sizeof want, f), fclose(f);
  }
  FILE *f = fopen("web/test/log.bin", "rb");
  TEST_ASSERT_NOT_NULL_MESSAGE(f, "run from the project's folder");
  TEST_ASSERT_EQUAL(sizeof want, fread(want, 1, sizeof want, f));
  fclose(f);
  TEST_ASSERT_EQUAL_MEMORY(want, flashBytes, sizeof want);
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(simulated_flash_behaves);
  RUN_TEST(nothing_is_written_without_a_log);
  RUN_TEST(rows_hold_what_was_measured);
  RUN_TEST(large_supplies_count_in_10_mA);
  RUN_TEST(a_row_cut_short_does_not_reach_the_next_log);
  RUN_TEST(silence_becomes_rows_without_a_reading);
  RUN_TEST(events);
  RUN_TEST(a_flood_of_events_is_limited);
  RUN_TEST(ends_with_the_output_if_asked);
  RUN_TEST(an_off_step_does_not_end_it);
  RUN_TEST(ends_when_full_and_never_erases_twice);
  RUN_TEST(a_new_log_takes_the_place_of_the_oldest);
  RUN_TEST(foreign_data_is_free_space);
  RUN_TEST(bad_sectors);
  RUN_TEST(waits_while_something_more_important_does);
  RUN_TEST(an_update_saves_everything_first);
  RUN_TEST(damaged_slots_are_noticed);
  RUN_TEST(power_cut_at_every_change);
  RUN_TEST(a_log_can_have_a_name);
  RUN_TEST(deleting_erases_nothing);
  RUN_TEST(starting_and_deleting_wears_all_sectors_alike);
  RUN_TEST(the_running_log_is_not_deleted);
  RUN_TEST(deleting_waits_and_survives_a_power_cut);
  RUN_TEST(a_listener_hears_every_slot);
  RUN_TEST(a_log_starts_and_ends_with_the_sequence);
  RUN_TEST(a_log_asked_for_during_the_sequence_starts_at_once);
  RUN_TEST(a_waiting_log_goes_with_its_sequence);
  RUN_TEST(a_log_by_hand_replaces_the_waiting_one);
  RUN_TEST(a_log_with_a_sequence_waits_for_the_output_to_be_off);
  RUN_TEST(a_log_that_fails_leaves_the_sequence_alone);
  RUN_TEST(a_ramp_is_one_event);
  RUN_TEST(the_page_reads_this_layout);
  RUN_TEST(rules_act_at_the_same_time_with_a_log);
  return UNITY_END();
}
