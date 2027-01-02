// One second of the live chart in 4 bytes. Volts x100 and amps in the model's unit() need 13 bits, the rest says what the supply was doing.
#pragma once
#include "supply.h"

struct Reading {
  uint16_t v;  // 0..12 volts, 13 output on, 14 constant current. 0xFFFF = no reading
  uint16_t i;  // 0..12 amps, 13..14 protection: 1 voltage, 2 current, 3 another. Without a reading: 1 = keypad unlocked
};

inline Reading readingOf(const Supply &s, bool released) {
  if (released || !s.online() || !s.model().known()) return {0xFFFF, uint16_t(released)};
  auto fit = [](uint16_t x, uint16_t most) { return x > most ? most : x; };
  return {uint16_t(fit(s.regs[R_V], 0x1FFF) | (s.on() ? 1 << 13 : 0) | (s.regs[R_CC] ? 1 << 14 : 0)),
          uint16_t(fit(s.regs[R_I] / s.model().unit(), 0x1FFF) | fit(s.regs[R_PROTECT], 3) << 13)};
}
