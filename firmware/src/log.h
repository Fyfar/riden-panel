// Records readings for hours, into flash. The rules:
// - Flash is written only while a log is running, and only in the area set aside for it.
// - Nothing here can switch the output or hold it up: the main loop calls save(), and each call does one short step.
// - Flash wears out by erasing. Rows are added to a ring of sectors, each erased once per round. A log never overwrites itself.
//
// - Deleting a log erases nothing, and the ring goes on behind it. Otherwise starting and deleting would wear out one sector.
//
// A sector is a LogHead and SLOTS slots of 16 bytes, read by web/src/log.ts. Slots are written in order, once each.
#pragma once
#include "control.h"

struct LogHead {
  uint32_t magic, sum;  // sum: crc16 of the rest
  uint32_t seq;         // rises with every sector ever used. That of a log's first sector, seq - nth, is the log's id
  uint32_t start;       // seconds since 1970, from the browser
  uint32_t rows;        // rows of this log in the sectors before
  uint16_t every, nth;  // seconds per row; sectors of this log before this one
  uint32_t unit;        // mA that the currents of the rows count in, and 1/100 W their power. 0 = 1
  uint32_t spare;
};
struct alignas(4) LogSlot {
  uint8_t kind = 0;  // 0xFF = not written. Bit 7 clear: a row with LogFlags. Set: an event
  uint8_t sum = 0;   // low byte of the crc16 with this byte 0
  union {
    // V x100, A x1000, W x100, the last two divided by the log's unit. v, i: the reading at the end of the row. min, max, avg: of all readings during it.
    struct __attribute__((packed)) { uint32_t vmin : 13, v : 13, vmax : 13, imin : 13, i : 13, imax : 13, iavg : 13, pavg : 16; } row;
    struct __attribute__((packed)) { uint16_t value; uint32_t at; uint16_t vset, iset, v, i; } event;  // at: seconds since the start; v, i: the reading
    char name[14];  // a part of the log's name, filled up with zeros
  };
  LogSlot() : row() {}
};
static_assert(sizeof(LogHead) == 32 && sizeof(LogSlot) == 16, "the page reads this layout");

enum LogFlags : uint8_t { L_ON = 1, L_CC = 2, L_NONE = 8, L_KEYPAD = 16 };  // at the end of the row; NONE = no reading during it
enum LogEvent : uint8_t { E_ON = 1, E_OFF, E_TRIP, E_SET, E_STEP, E_SILENT, E_KEYPAD, E_BACK, E_MARK, E_DROPPED, E_END, E_CC, E_CV, E_NAME };  // E_NAME: up to two, the first slots of a log
enum LogEnd : uint8_t { END_NONE, END_USER, END_OUTPUT, END_FULL, END_UPDATE, END_FLASH, END_SEQUENCE };

class Log {
 public:
  static const uint32_t SECTOR = 4096, SLOTS = (SECTOR - sizeof(LogHead)) / 16;
  Log(const Supply &supply, const Control &control) : s(supply), c(control) {}

  void begin();  // finds the newest log
  const char *start(uint32_t every, uint32_t time, bool withOutput, const char *name = "");  // "" or why not
  // The same for a log that starts and ends with the sequence that waits or runs now. It waits in RAM, and is forgotten if that run is called off.
  const char *startWithSequence(uint32_t every, uint32_t time, const char *name = "");
  uint16_t waits() const { return asked.every; }  // seconds per row of the log that waits for a sequence, 0 = none
  void remove(uint32_t log);  // 0: all. Never the running one. save() does the work
  void stop(LogEnd why);
  bool mark();
  void watch();          // takes new readings and closes rows; call it all the time
  void save(bool busy);  // at most one erase or write. busy: something more important waits
  void finish();         // saves everything now, before a restart
  // Flash with what is not saved yet laid over it.
  void read(uint32_t n, uint32_t from, uint8_t *out, uint32_t size) const;  // n: the sector

  bool running() const { return active; }
  uint32_t id = 0, startTime = 0, rows = 0;  // of the running or the last log since the start
  uint16_t every = 0, marks = 0;
  uint8_t unit = 1;  // as in LogHead
  LogEnd ended = END_NONE;
  uint32_t erases = 0;
  uint32_t room() const;  // slots left
  LogSlot slotNow(LogEvent type, uint16_t value) const;  // an event of this moment
  void (*onSlot)(const LogSlot &slot, uint32_t row) = nullptr;  // gets every row and event but E_END and E_NAME, with the number of the row

 private:
  static const uint8_t PAGE = 256 / 16, WAITING = 24;
  const Supply &s;
  const Control &c;
  bool active = false, ending = false, withOutput = false, ready = false;  // ready: the present sector has its head
  uint32_t newest = LOG_SECTORS - 1, lastSeq = 0;
  uint32_t sector = 0, used = 0, tried = 0, nth = 0, saved = 0;  // saved: rows in flash
  bool removing = false;
  uint32_t removeId = 0, removeAt = 0;  // removeAt: the next sector to look at
  uint8_t bad = 0;                                                // sectors in a row that failed
  struct { uint16_t every = 0; uint32_t time = 0, askedAt = 0, run = 0; char name[29] = ""; } asked;  // waits for a sequence
  uint32_t ofRun = 0;  // the run that the log ends with, 0 = none
  LogSlot wait[WAITING];
  uint8_t waiting = 0;
  uint32_t rowAt = 0, waitSince = 0;
  // the row being collected
  uint32_t seen = 0, sum[2] = {}, count = 0;
  LogSlot now;
  // for events
  uint8_t was = 0;
  uint16_t wasV = 0, wasI = 0, wasTrip = 0, dropped = 0, budget = 0;
  int8_t wasStep = -1;
  uint8_t wasBegun = 0;
  bool wasResting = false;

  const char *unfit(uint32_t every, const char *name) const;
  void follow();
  void clean();
  void closeRow();
  void push(LogSlot &slot);
  void event(LogEvent type, uint16_t value = 0);
  void compare(uint8_t is);
  bool write(uint32_t from, const void *data, uint32_t n);
  bool open();
  void next(bool failed);
};
