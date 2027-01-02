// Spares the flash: every save erases a whole sector, and a script may change settings all day.
// Changes are saved together, a few seconds after the last one, and at most once a minute.
#pragma once
#include "control.h"

class Saver {
 public:
  explicit Saver(bool (*write)(const Control &)) : write(write) {}  // write: false when there was nothing new to save
  void store(const Control &c) {
    changedAt = millis();
    if (!waiting) firstAt = changedAt;
    waiting = &c;
  }
  void tick() {
    if (!waiting || (savedAt && millis() - savedAt < 60000)) return;
    if (millis() - changedAt >= 3000 || millis() - firstAt >= 60000) flush();  // the second: for changes that never pause
  }
  void flush() {  // now, before a restart
    if (waiting && write(*waiting)) savedAt = stamp();
    waiting = nullptr;
  }

 private:
  bool (*write)(const Control &);
  const Control *waiting = nullptr;  // has something to save
  uint32_t savedAt = 0, changedAt = 0, firstAt = 0;
};
