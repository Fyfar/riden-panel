#include "log.h"
#include <string.h>
#include <algorithm>

const uint32_t MAGIC = 0x32474C52;  // "RLG2"
const uint32_t DELETED = 0x00474C52;  // MAGIC with some bits cleared, which needs no erasing
const uint32_t CLEAN = 25;            // sectors at a time: about as long as erasing one
const uint32_t SAVE_MS = 60000;     // a power cut loses at most this much
const uint8_t BURST = 20, KEEP = 5; // events at once; the last few are kept for the important ones

static uint32_t sumOf(const LogHead &h) { return crc16(reinterpret_cast<const uint8_t *>(&h.seq), sizeof h - 8); }
static uint8_t sumOf(LogSlot slot) {
  slot.sum = 0;
  return crc16(reinterpret_cast<const uint8_t *>(&slot), sizeof slot);
}

// On a smaller chip the addresses start again from 0, where the program is.
static bool tooSmall() { return flashSize() < LOG_AT + LOG_SECTORS * Log::SECTOR; }

void Log::begin() {
  if (tooSmall()) return;
  for (uint32_t n = 0; n < LOG_SECTORS; n++) {
    LogHead h;
    if (!flashRead(LOG_AT + n * SECTOR, &h, sizeof h) || (h.magic != MAGIC && h.magic != DELETED) || h.sum != sumOf(h) || h.seq <= lastSeq) continue;
    lastSeq = h.seq;
    newest = n;
  }
}

const char *Log::unfit(uint32_t seconds, const char *name) const {
  if (c.updating) return "an update is being installed";
  if (seconds < 1 || seconds > 3600) return "the interval must be 1 to 3600 seconds";
  if (strlen(name) > 2 * sizeof LogSlot().name) return "the name can have 28 bytes";
  for (const char *x = name; *x; x++)
    if (uint8_t(*x) < ' ') return "the name must be one line of text";
  if (tooSmall()) return "logging needs a board with 4 MB of flash";
  if (!s.model().known()) return "the supply has not answered yet or is not supported";
  return "";
}

const char *Log::start(uint32_t seconds, uint32_t time, bool with, const char *name) {
  if (active) return "a log is already running";
  const char *problem = unfit(seconds, name);
  if (*problem) return problem;
  const size_t length = strlen(name);
  active = true;
  ofRun = 0;
  ending = ready = false;
  withOutput = with;
  every = seconds, unit = s.model().unit(), startTime = time, id = lastSeq + 1, ended = END_NONE;
  sector = (newest + 1) % LOG_SECTORS;
  used = nth = saved = rows = tried = marks = waiting = bad = dropped = 0;
  budget = BURST;
  rowAt = millis();
  now = LogSlot(), count = 0, sum[0] = sum[1] = 0;  // the last log may have ended within a row
  seen = s.lastOk;
  was = c.released ? L_NONE | L_KEYPAD : !s.online() ? L_NONE : s.on() ? L_ON : 0;  // without L_CC, so a log that starts in CC says so
  wasV = s.regs[R_VSET], wasI = s.regs[R_ISET], wasTrip = s.regs[R_PROTECT], wasStep = c.step, wasBegun = c.begun, wasResting = c.resting;
  for (size_t at = 0; at < length; at += sizeof LogSlot().name) {
    LogSlot part;
    part.kind = 0x80 | E_NAME;
    memcpy(part.name, name + at, std::min(length - at, sizeof part.name));
    push(part);
  }
  return "";
}

const char *Log::startWithSequence(uint32_t seconds, uint32_t time, const char *name) {
  watch();  // the log of the run before may not have noticed its end yet
  if (active && !ending) return "a log is already running";
  if (!c.going(c.runs)) return "no sequence waits or runs";
  const char *problem = unfit(seconds, name);
  if (*problem) return problem;
  asked.every = seconds, asked.time = time, asked.askedAt = millis(), asked.run = c.runs;
  strcpy(asked.name, name);  // unfit() has checked its length
  follow();
  return "";
}

// Starts the log that waits, once its sequence runs. Whatever goes wrong here, the sequence doesn't notice.
void Log::follow() {
  if (!asked.every) return;
  if (c.going(asked.run)) {
    if (c.step < 0 || (active && ending)) return;  // not yet, or the last log is still being saved
    if (!active && !*start(asked.every, asked.time + (millis() - asked.askedAt) / 1000, false, asked.name)) ofRun = asked.run;
  }
  asked.every = 0;  // started, called off, or another log is running
}

void Log::remove(uint32_t log) {
  if (tooSmall()) return;
  while (removing) clean();
  removing = true, removeId = log, removeAt = 0;
}

// Looks at each head anew: a log may have started meanwhile and taken a sector.
void Log::clean() {
  uint32_t done = 0;
  for (; removeAt < LOG_SECTORS; removeAt++) {
    const uint32_t at = LOG_AT + removeAt * SECTOR;
    LogHead h;
    if (!flashRead(at, &h, sizeof h) || h.magic != MAGIC || h.sum != sumOf(h)) continue;
    const uint32_t log = h.seq - h.nth;
    if ((removeId && log != removeId) || (active && log == id)) continue;
    if (done++ == CLEAN) return;
    flashWrite(at, &DELETED, sizeof DELETED);
  }
  removing = false;
}

uint32_t Log::room() const {
  uint32_t all = (LOG_SECTORS - tried) * SLOTS + (ready ? SLOTS - used : used ? SLOTS : 0);  // used, not ready: erased, without its head
  return all > waiting ? all - waiting : 0;
}

void Log::push(LogSlot &slot) {
  if (waiting == WAITING) return;  // can't happen: save() ignores busy long before
  if (!waiting) waitSince = millis();
  slot.sum = sumOf(slot);
  wait[waiting++] = slot;
  if (onSlot && slot.kind != (0x80 | E_END) && slot.kind != (0x80 | E_NAME)) onSlot(slot, rows);
}

LogSlot Log::slotNow(LogEvent type, uint16_t value) const {
  // Rounded up, to the row that this will be in.
  uint32_t into = (millis() - rowAt + 999) / 1000;
  LogSlot e;
  e.kind = 0x80 | type;
  e.event = {value, rows * every + (into < every ? into : every), s.regs[R_VSET], s.regs[R_ISET], s.regs[R_V], s.regs[R_I]};
  return e;
}

void Log::event(LogEvent type, uint16_t value) {
  if (!active || ending) return;
  bool minor = type == E_SET || type == E_STEP || type == E_CC || type == E_CV;
  if (type != E_END && (budget <= (minor ? KEEP : 0) || waiting >= WAITING - 4 || room() <= 2)) {
    dropped++;
    return;
  }
  if (budget) budget--;
  LogSlot e = slotNow(type, value);
  push(e);
}

bool Log::mark() {
  if (!active || ending) return false;
  event(E_MARK, ++marks);
  return true;
}

void Log::stop(LogEnd why) {
  if (!active || ending) return;
  event(E_END, why);
  ended = why;
  ending = true;  // save() does the rest
}

// What has happened since the last look.
void Log::compare(uint8_t is) {
  if (is & L_NONE) {
    if (is != was) event(is & L_KEYPAD ? E_KEYPAD : E_SILENT);
    was = is | (was & (L_ON | L_CC));
    return;
  }
  if (was & L_NONE) event(E_BACK);
  uint16_t v = s.regs[R_VSET], i = s.regs[R_ISET], trip = s.regs[R_PROTECT];
  bool on = is & L_ON, wasOn = was & L_ON;
  if (trip && trip != wasTrip) event(E_TRIP, trip);
  else if (on != wasOn) event(on ? E_ON : E_OFF, on ? 0 : c.why);
  if (on && ((is ^ (wasOn ? was : 0)) & L_CC)) event(is & L_CC ? E_CC : E_CV);
  const bool again = c.ramping() && c.begun != wasBegun;  // a single ramp repeats and falls back to 0 V
  if (c.step >= 0 && (c.step != wasStep || again)) event(E_STEP, c.step + 1);
  else if ((v != wasV || i != wasI) && !c.setByRamp(v, i)) event(E_SET);  // a ramp is one event, however long
  was = is, wasV = v, wasI = i, wasTrip = trip, wasStep = c.step, wasBegun = c.begun;
  if ((wasOn || wasResting) && !on && !c.resting && withOutput) stop(END_OUTPUT);  // an Off step of a sequence is not the end
  wasResting = c.resting;
}

void Log::closeRow() {
  if (count) {
    now.row.iavg = (sum[0] + count / 2) / count;
    now.row.pavg = (sum[1] + count / 2) / count;
  } else {
    now = LogSlot();
    now.kind = L_NONE | (c.released ? L_KEYPAD : 0);
  }
  if (budget < BURST) budget = budget + every > BURST ? BURST : budget + every;  // one event a second on average
  if (dropped && budget > KEEP && waiting < WAITING - 4 && room() > 2) {
    uint16_t n = dropped;
    dropped = 0;
    event(E_DROPPED, n);
  }
  push(now);
  rows++;
  now = LogSlot(), count = 0, sum[0] = sum[1] = 0;
}

void Log::watch() {
  follow();
  if (!active || ending) return;
  bool none = c.released || !s.online();
  uint8_t state = none ? L_NONE | (c.released ? L_KEYPAD : 0) : !s.on() ? 0 : s.regs[R_CC] ? L_ON | L_CC : L_ON;
  if (none) {
    if (state != (was & ~(L_ON | L_CC))) compare(state);
  } else if (s.lastOk != seen) {
    seen = s.lastOk;
    const uint32_t watts = s.reg32(R_P) / unit;
    const uint16_t v = s.regs[R_V], i = std::min((s.regs[R_I] + unit / 2) / unit, 0x1FFF);
    auto &r = now.row;
    r.v = v, r.i = i;
    if (!count || v < r.vmin) r.vmin = v;
    if (!count || v > r.vmax) r.vmax = v;
    if (!count || i < r.imin) r.imin = i;
    if (!count || i > r.imax) r.imax = i;
    sum[0] += i;
    sum[1] += watts > 0xFFFF ? 0xFFFF : watts;
    count++;
    now.kind = state;
    compare(state);
  }
  while (!ending && millis() - rowAt >= every * 1000u) {  // late: the seconds nobody measured become rows without a reading
    if (waiting >= WAITING - 2) return;  // save() catches up first
    rowAt += every * 1000u;
    if (room() <= 2) return stop(END_FULL);
    closeRow();
  }
  if (ofRun && !c.going(ofRun) && !c.offPending()) stop(END_SEQUENCE);  // with the switch-off in it, if there is one
}

// The only way to write to the log's flash.
bool Log::write(uint32_t from, const void *data, uint32_t n) {
  if (!active || sector >= LOG_SECTORS || from + n > SECTOR || tooSmall()) return false;
  uint32_t at = LOG_AT + sector * SECTOR + from, back[4];
  if (!flashWrite(at, data, n)) return false;
  for (uint32_t k = 0; k < n; k += sizeof back)
    if (!flashRead(at + k, back, sizeof back) || memcmp(back, static_cast<const uint8_t *>(data) + k, sizeof back)) return false;
  return true;
}

// The first step erases, the second writes the head.
bool Log::open() {
  uint32_t at = LOG_AT + sector * SECTOR;
  if (!active || sector >= LOG_SECTORS || tooSmall()) return false;
  if (!used) {
    tried++;
    erases++;
    used = 1;
    return flashErase(at);
  }
  LogHead h = {MAGIC, 0, lastSeq + 1, startTime, saved, every, uint16_t(nth), unit > 1 ? unit : 0u, 0};
  h.sum = sumOf(h);
  if (!write(0, &h, sizeof h)) return false;
  lastSeq++;
  newest = sector;
  ready = true;
  used = 0;
  return true;
}

void Log::next(bool failed) {
  if (ready) nth++;
  bad = failed ? bad + 1 : 0;
  ready = false;
  used = 0;
  sector = (sector + 1) % LOG_SECTORS;
  if (bad < 3 && tried < LOG_SECTORS) return;
  if (ended == END_NONE) ended = bad >= 3 ? END_FLASH : END_FULL;
  active = ending = false;
}

void Log::save(bool busy) {
  bool full = waiting >= WAITING - 6;
  if (removing && !busy && !(active && full)) return clean();
  if (!active) return;
  if (busy && !full) return;
  if (!ready) {
    if (!open()) next(true);
    return;
  }
  if (!waiting) {
    if (ending) active = ending = false;
    return;
  }
  // Up to the end of a flash page: some chips don't like a write across two.
  uint32_t from = sizeof(LogHead) + used * sizeof(LogSlot), n = PAGE - from / sizeof(LogSlot) % PAGE;
  if (waiting < n && !ending && millis() - waitSince < SAVE_MS) return;
  if (waiting < n) n = waiting;
  if (!write(from, wait, n * sizeof(LogSlot))) return next(true);  // again in another sector
  for (uint32_t k = 0; k < n; k++) saved += !(wait[k].kind & 0x80);
  used += n;
  waiting -= n;
  bad = 0;
  waitSince = millis();
  memmove(static_cast<void *>(wait), wait + n, waiting * sizeof(LogSlot));
  if (used == SLOTS && (waiting || !ending)) next(false);
}

void Log::finish() {
  removing = false;  // what is left stays in the list
  for (int k = 0; k < 20 && active; k++) save(false);
}

void Log::read(uint32_t n, uint32_t from, uint8_t *out, uint32_t size) const {
  if (!flashRead(LOG_AT + n * SECTOR + from, out, size)) memset(out, 0, size);
  if (!active || !ready || n != sector) return;
  uint32_t first = sizeof(LogHead) + used * sizeof(LogSlot), count_ = waiting < SLOTS - used ? waiting : SLOTS - used;
  const uint8_t *bytes = reinterpret_cast<const uint8_t *>(wait);
  for (uint32_t k = 0; k < size; k++)
    if (from + k >= first && from + k < first + count_ * sizeof(LogSlot)) out[k] = bytes[from + k - first];
}
