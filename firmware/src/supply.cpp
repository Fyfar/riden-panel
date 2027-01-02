#include "supply.h"
#include <string.h>

uint16_t crc16(const uint8_t *p, size_t n) {
  uint16_t c = 0xFFFF;
  while (n--) {
    c ^= *p++;
    for (int i = 0; i < 8; i++) c = c & 1 ? (c >> 1) ^ 0xA001 : c >> 1;
  }
  return c;
}

// One Modbus request and its reply.
// ponytail: blocks ~150 ms per call, fine for a few browsers; add a queue if the page or scripts feel slow.
bool Supply::modbus(uint8_t fn, uint16_t addr, uint16_t val, uint8_t *reply, size_t len) {
  uint8_t req[8] = {address, fn, uint8_t(addr >> 8), uint8_t(addr), uint8_t(val >> 8), uint8_t(val)};
  uint16_t c = crc16(req, 6);
  req[6] = c;
  req[7] = c >> 8;
  const size_t got = lineAsk(req, 8, reply, len);
  const bool whole = got == len && crc16(reply, len - 2) == (reply[len - 2] | reply[len - 1] << 8);
  const bool ok = whole && reply[0] == address && reply[1] == fn && (fn == 3 ? reply[2] == len - 5 : !memcmp(reply, req, 6));
  judge(ok, !got ? NO_ANSWER : got < len ? INCOMPLETE : !whole ? DAMAGED : WRONG);
  return ok;
}

void Supply::judge(bool ok, Failure how) {
  if (probing) return;
  asked++;
  if (ok) {
    failedInRow = 0;
    return;
  }
  failed[how]++;
  if (failedInRow < 3 && ++failedInRow == 3) troubles++, trouble = how;
}

bool Supply::read(uint16_t addr, uint16_t n, uint16_t *out) {
  uint8_t r[5 + 2 * 42];
  if (!modbus(3, addr, n, r, 5 + 2 * n)) return false;
  for (int i = 0; i < n; i++) out[i] = r[3 + 2 * i] << 8 | r[4 + 2 * i];
  return true;
}

bool Supply::answers(uint8_t at) {
  uint8_t old = address;
  uint16_t model;
  bool there = false;
  address = at;
  probing = true;
  for (int i = 0; i < 3 && !there; i++) there = read(R_ID, 1, &model);
  address = old;
  probing = false;
  return there;
}

// Safe to retry: writing the same value twice is harmless. But not switching on: a cutoff may have tripped since, and the reply was lost.
bool Supply::write(uint16_t addr, uint16_t val) {
  uint8_t r[8];
  const int tries = addr == R_ON && val ? 1 : 3;
  for (int i = 0; i < tries; i++)
    if (modbus(6, addr, val, r, 8)) return true;
  return false;
}

bool Supply::poll(bool all) {
  if (!read(0, 42, regs)) return false;
  if (all || !haveSlow || ++count >= 10) {
    count = 0;
    if (read(R_OVP, 2, prot) && read(67, 6, opts)) haveSlow = true;
  }
  if (haveSlow) lastOk = stamp();
  return haveSlow;
}
