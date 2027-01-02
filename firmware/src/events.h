// The latest events, for finding out later what happened and who did it. Kept in RAM only: a fault that repeats would wear the flash.
// It only records. Nothing here talks to the supply or changes what it does.
#pragma once
#include <stddef.h>
#include <stdint.h>

// web/src/events.ts has the same lists.
enum EventKind : uint8_t {
  EV_TEXT,      // belongs to the event before it
  EV_START,     // value: the chip's reset reason, a: exception, ip: its address
  EV_ON,        // a, b: the settings
  EV_OFF,       // a, b: the reading, value: why
  EV_TRIP,      // a, b: the reading, value: the supply's code, and the temperature in the high byte
  EV_SET, EV_CUTOFFS,  // a, b: volts and amps
  EV_SEQ_START,  // value: number of steps
  EV_SEQ_END,    // value: why
  EV_REFUSED, EV_FAILED,  // value: the SCPI code. The line follows as text
  EV_COMM,       // value: Supply::Failure
  EV_SILENT, EV_BACK, EV_CONNECTED, EV_DISCONNECTED,
  EV_WIFI_LOST, EV_WIFI,
  EV_JOINED, EV_LEFT, EV_TURNED_AWAY, EV_BROWSER,  // clients of the SCPI port
};
enum Who : uint8_t { NOBODY, BY_PANEL, BY_SCPI };
struct Source { uint32_t ip = 0; Who who = NOBODY; };

struct alignas(4) Event {
  EventKind kind;
  union {
    struct __attribute__((packed)) {
      Who who;
      int16_t value;
      uint32_t at;  // seconds since the start, of the first one
      uint32_t ip;
      uint16_t count, lasted;  // how often it happened in a row, and seconds from the first to the last
      uint16_t a, b;           // volts x100, amps x1000
    };
    char text[19];
  };
};
static_assert(sizeof(Event) == 20, "the page reads this layout");

class Events {
 public:
  static const uint32_t SLOTS = 64;
  struct Head {
    uint32_t format, boot, now, first, slots, changes;  // first: number of the oldest event, slots: how many follow
  };
  Source by;  // who is being served. Nobody: the board acts by itself
  uint32_t boot = 0;     // tells a page that the board has restarted
  uint32_t changes = 0;  // rises with every event, also a repeated one

  void add(EventKind kind, int value = 0, uint16_t a = 0, uint16_t b = 0, const char *text = nullptr) { add(by, kind, value, a, b, text); }
  void add(const Source &who, EventKind kind, int value = 0, uint16_t a = 0, uint16_t b = 0, const char *text = nullptr);
  uint32_t size() const { return used; }
  const Event &at(uint32_t k) const { return ring[(oldest + k) % SLOTS]; }  // 0 = the oldest
  Head head() const;

 private:
  Event ring[SLOTS] = {};
  uint32_t oldest = 0, used = 0, first = 0;
  void drop();
  void put(const Event &e);
};
