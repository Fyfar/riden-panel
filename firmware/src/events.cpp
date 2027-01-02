#include "events.h"
#include <string.h>
#include "board.h"

// An event goes together with its text.
void Events::drop() {
  do oldest = (oldest + 1) % SLOTS, used--;
  while (used && at(0).kind == EV_TEXT);
  first++;
}

void Events::put(const Event &e) {
  if (used == SLOTS) drop();
  ring[(oldest + used++) % SLOTS] = e;
}

void Events::add(const Source &who, EventKind kind, int value, uint16_t a, uint16_t b, const char *text) {
  const uint32_t now = millis() / 1000;
  Event note = {};
  note.kind = EV_TEXT;
  for (size_t k = 0; text && k < sizeof note.text && text[k]; k++) note.text[k] = text[k] < ' ' || text[k] > '~' ? '?' : text[k];
  changes++;

  const bool texted = used && at(used - 1).kind == EV_TEXT;
  if (used) {
    Event &last = ring[(oldest + used - 1 - texted) % SLOTS];
    if (last.kind == kind && last.who == who.who && last.ip == who.ip && last.value == value && texted == !!text &&
        (!text || !memcmp(at(used - 1).text, note.text, sizeof note.text))) {
      const uint32_t lasted = now - last.at;
      if (last.count < 0xFFFF) last.count++;
      last.lasted = lasted > 0xFFFF ? 0xFFFF : lasted;
      last.a = a, last.b = b;
      return;
    }
  }
  Event e = {};
  e.at = now, e.ip = who.ip, e.count = 1, e.a = a, e.b = b, e.value = value, e.kind = kind, e.who = who.who;
  put(e);
  if (text) put(note);
}

Events::Head Events::head() const { return {0x31545645, boot, uint32_t(millis() / 1000), first, used, changes}; }
