// A simulated supply for the tests.
#pragma once
#include <string.h>
#include <unity.h>
#include "../src/control.h"

extern const char VERSION[];
const char VERSION[] = "test";

static unsigned long now;
static uint16_t reg[128];
static bool dead;          // the supply doesn't answer
static uint8_t simAddress; // of the supply; it is silent when asked at another one
static bool readsFail;     // writes work, but no register can be read
static int loseReplies;    // carries out the next writes but loses the replies
static int asked, offAt;   // requests so far, and which of them told the output to go off
static int onWrites;       // how often the output was told to go on
static int ignoreReg = -1; // writes to this register are confirmed but ignored
static int badReg = -1;    // writes to this register fail

unsigned long millis() { return now; }

static size_t replyBytes = 999;  // how many arrive at most
static bool replyDamaged;        // the last byte is wrong
static int badReplies;           // so many more, then all is well again

static size_t damage(uint8_t *r, size_t len) {
  if (!badReplies) return len;
  badReplies--;
  if (replyDamaged) r[len - 1] ^= 1;
  return len < replyBytes ? len : replyBytes;
}

size_t lineAsk(const uint8_t *q, size_t n, uint8_t *r, size_t len) {
  bool silent = dead || q[0] != simAddress;
  now += silent ? 300 : 142;
  uint16_t addr = q[2] << 8 | q[3], val = q[4] << 8 | q[5];
  asked++;
  if (q[1] == 6 && addr == R_ON && !val && !offAt) offAt = asked;
  if (silent || (readsFail && q[1] == 3) || n != 8 || crc16(q, 6) != (q[6] | q[7] << 8) || (q[1] == 6 && addr == badReg)) return 0;
  if (q[1] == 6) {
    if (addr == R_ON && val) onWrites++;
    if (addr != ignoreReg) reg[addr] = val;
    if (loseReplies > 0) return loseReplies--, 0;
    memcpy(r, q, 8);
    return damage(r, len);
  }
  r[0] = simAddress, r[1] = 3, r[2] = 2 * val;
  for (int i = 0; i < val; i++) r[3 + 2 * i] = reg[addr + i] >> 8, r[4 + 2 * i] = reg[addr + i];
  uint16_t c = crc16(r, len - 2);
  r[len - 2] = c, r[len - 1] = c >> 8;
  return damage(r, len);
}

// The log's flash. Writing only clears bits, as in a real chip.
static uint8_t flashBytes[(LOG_SECTORS + 2) * 4096];  // the last two are for the settings
static uint32_t flashFrom, flashTo;         // what may be changed, the log's part unless a test says otherwise
static uint32_t flashChip = 4 << 20;
static int flashOps, flashCut;              // how often it was changed; the power goes off during change number flashCut
static int flashErased[LOG_SECTORS];
static bool (*flashBad)(uint32_t sector);   // sectors that no longer hold what is written
static bool flashOutside;                   // something was written outside
struct PowerCut {};

uint32_t flashSize() { return flashChip; }
static uint8_t *flashChange(uint32_t at, size_t &n) {
  if (at < flashFrom || at + n > flashTo) return flashOutside = true, nullptr;
  if (++flashOps == flashCut) n /= 2;
  return flashBytes + (at - LOG_AT);
}
bool flashErase(uint32_t at) {
  size_t n = 4096;
  uint8_t *p = at % 4096 ? nullptr : flashChange(at, n);
  if (!p) return false;
  if (at < LOG_AT + LOG_SECTORS * 4096) flashErased[(at - LOG_AT) / 4096]++;
  memset(p, 0xFF, n);
  if (flashOps == flashCut) throw PowerCut();
  return true;
}
bool flashWrite(uint32_t at, const void *data, size_t n) {
  size_t part = n;
  uint8_t *p = at % 4 || n % 4 ? nullptr : flashChange(at, part);
  if (!p) return false;
  if (!flashBad || !flashBad((at - LOG_AT) / 4096))
    for (size_t k = 0; k < part; k++) p[k] &= static_cast<const uint8_t *>(data)[k];
  if (flashOps == flashCut) throw PowerCut();
  return true;
}
bool flashRead(uint32_t at, void *data, size_t n) {
  if (at < LOG_AT || at + n > LOG_AT + sizeof flashBytes) return false;
  memcpy(data, flashBytes + (at - LOG_AT), n);
  return true;
}

void setUp() {
  memset(flashBytes, 0xFF, sizeof flashBytes);
  memset(flashErased, 0, sizeof flashErased);
  flashFrom = LOG_AT, flashTo = LOG_AT + LOG_SECTORS * 4096;
  flashChip = 4 << 20, flashOps = flashCut = 0, flashBad = nullptr, flashOutside = false;
  now = 1000;
  memset(reg, 0, sizeof reg);
  badReplies = 0, replyBytes = 999, replyDamaged = false;
  simAddress = 1, dead = readsFail = false, loseReplies = onWrites = asked = offAt = 0, badReg = ignoreReg = -1;
  reg[R_ID] = 60066, reg[R_VIN] = 2008, reg[R_VSET] = 500, reg[R_ISET] = 1000, reg[R_OVP] = 1600, reg[R_OCP] = 3000, reg[R_I] = 500;
}
