// The settings as bytes, kept in two sectors of flash in turn. A save goes over the older copy, so losing power at any moment leaves
// either the old settings or the new ones. No Arduino here: the tests cut the power.
#pragma once
#include <string.h>
#include "supply.h"

class Twice {
 public:
  static const uint32_t SIZE = 1024;
  struct Tail { uint32_t magic, count, sum; };
  static const uint32_t ROOM = SIZE - sizeof(Tail);  // for settings
  alignas(4) uint8_t data[SIZE];

  void begin() {
    const uint32_t first = load(0), second = load(1);  // the second stays in data, whole or not: an older version wrote no tail
    now = second >= first;
    if (!now) load(0);
    count = now ? second : first;
  }
  // False when it could not be written. The copy from before is still there then.
  bool save() {
    Tail t = {MAGIC, count + 1, 0};
    memcpy(data + ROOM, &t, sizeof t);
    t.sum = crc16(data, SIZE - sizeof t.sum);
    memcpy(data + ROOM, &t, sizeof t);
    for (int k = 0; k < 2; k++) {
      erases++;
      if (!flashErase(SETTINGS_AT[!now]) || !flashWrite(SETTINGS_AT[!now], data, SIZE) || !written(SETTINGS_AT[!now])) continue;
      now = !now, count++;
      return true;
    }
    return false;
  }
  uint32_t erases = 0;

 private:
  static const uint32_t MAGIC = 0x54574331;
  bool now = true;     // which copy is the newest
  uint32_t count = 0;  // rises with every save, 0 = no copy with a tail

  uint32_t load(int k) {  // returns its count, 0 if it is not whole
    Tail t;
    if (!flashRead(SETTINGS_AT[k], data, SIZE)) memset(data, 0xFF, SIZE);
    memcpy(&t, data + ROOM, sizeof t);
    return t.magic == MAGIC && t.sum == crc16(data, SIZE - sizeof t.sum) ? t.count : 0;
  }
  bool written(uint32_t at) const {
    alignas(4) uint8_t part[64];
    for (uint32_t k = 0; k < SIZE; k += sizeof part)
      if (!flashRead(at + k, part, sizeof part) || memcmp(part, data + k, sizeof part)) return false;
    return true;
  }
};
