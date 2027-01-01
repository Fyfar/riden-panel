// Spares the flash: every save erases a whole sector, and a script may change settings all day.
// A change is saved at once if the last one was over a minute ago, otherwise when that minute is over.
#pragma once
#include "control.h"

struct Kept { Saved saved; Steps steps; };

class Saver {
 public:
  explicit Saver(bool (*write)(const Kept &)) : write(write) {}  // write: false when there was nothing new to save
  void store(const Control &c) {
    latest = {c.saved, c.seq};
    waiting = true;
    tick();
  }
  void tick() {
    if (!savedAt || millis() - savedAt >= 60000) flush();
  }
  void flush() {  // now, before a restart
    if (waiting && write(latest)) savedAt = stamp();
    waiting = false;
  }

 private:
  bool (*write)(const Kept &);
  Kept latest;
  bool waiting = false;
  uint32_t savedAt = 0;
};
