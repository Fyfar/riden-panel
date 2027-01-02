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

// Setpoints, readings, cutoffs and memories are pairs: volts at an even address, amps behind it.
static bool isPair(uint16_t addr) { return (addr >= R_VSET && addr <= R_I) || addr >= R_OVP; }
static uint16_t fit16(uint32_t x) { return x > 0xFFFF ? 0xFFFF : x; }
static uint16_t fromSupply(const Model &m, uint16_t addr, uint16_t x) {
  if (!isPair(addr)) return x;
  return addr % 2 ? fit16((x * 1000UL + m.perAmp / 2) / m.perAmp) : (x + m.perVolt / 2) / m.perVolt;
}
static uint16_t toSupply(const Model &m, uint16_t addr, uint16_t x) {
  if (!isPair(addr)) return x;
  return fit16(addr % 2 ? (uint32_t(x) * m.perAmp + 500) / 1000 : uint32_t(x) * m.perVolt);
}

bool Supply::read(uint16_t addr, uint16_t n, uint16_t *out) {
  uint8_t r[5 + 2 * 42];
  if (!modbus(3, addr, n, r, 5 + 2 * n)) return false;
  auto at = [&](int i) { return uint16_t(r[3 + 2 * i] << 8 | r[4 + 2 * i]); };
  const Model m = addr == R_ID ? modelOf(at(0)) : model();  // the whole block tells by itself whose it is
  for (int i = 0; i < n; i++) out[i] = fromSupply(m, addr + i, at(i));
  if (addr <= R_P && addr + n > R_P + 1) {  // 32 bits, with as many digits as the volts
    const uint32_t watts = (uint32_t(at(R_P - addr)) << 16 | at(R_P + 1 - addr)) / m.perVolt;
    out[R_P - addr] = watts >> 16, out[R_P + 1 - addr] = watts;
  }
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
  if (!model().known() && (addr != R_ON || val)) return false;
  uint8_t r[8];
  val = toSupply(model(), addr, val);
  const int tries = addr == R_ON && val ? 1 : 3;
  for (int i = 0; i < tries; i++)
    if (modbus(6, addr, val, r, 8)) return true;
  return false;
}

bool Supply::poll(bool all) {
  const uint16_t before = regs[R_ID];
  if (!read(0, 42, regs)) return false;
  if (regs[R_ID] != before) haveSlow = false;  // another supply, with cutoffs of its own
  if (all || !haveSlow || ++count >= 10) {
    count = 0;
    if (read(R_OVP, 2, prot) && read(67, 6, opts)) haveSlow = true;
  }
  if (haveSlow) lastOk = stamp();
  return haveSlow;
}
