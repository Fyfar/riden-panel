// SCPI commands. A line is checked completely first; if anything in it is wrong, nothing is carried out.
// Settings next to each other in a line reach the supply together, in a safe order, and before any OUTP ON.
#pragma once
#include <string>
#include "control.h"
#include "scpi/scpi.h"

class Scpi {
 public:
  Scpi(Supply &supply, Control &control, void (*store)(const Control &));
  ~Scpi() { SCPI_ErrorClear(&ctx); }  // errors nobody asked for still hold their texts
  Scpi(const Scpi &) = delete;
  Scpi &operator=(const Scpi &) = delete;
  // Runs one line and returns what it answers, ending in \n, or "" when there is nothing to say.
  std::string run(const std::string &line);
  bool refused = false;  // the last line was wrong, so nothing was done
  bool failed = false;   // the supply did not do what the last line asked
  int code = 0;           // of the first error in the last line
  std::string errors();  // takes every waiting error

  // For the command functions in scpi.cpp
  Supply &s;
  Control &c;
  void (*store)(const Control &);
  bool dry = false;       // checking only
  bool remote = false;    // the line has asked for the keypad lock before
  bool fresh = false;     // this line has read the supply since the last change
  int32_t want[FIELDS];   // settings not sent yet
  bool keep = false;      // this line has changed something to be kept in flash
  uint32_t turnAt = 0;    // when the rules had their last turn
  uint32_t told = 0;      // steps that this line asks for
  Steps checked;          // the sequence as this line would leave it
  bool busy = false;      // while checking: a sequence would wait or run at this point of the line
  Steps &plan() { return dry ? checked : c.seq; }
  std::string out;
  void stage(int field, int32_t value);
  bool flush();
  bool turn();  // gives the rules their turn within a long line. False: the output goes off, so the rest must not be done
  bool idle() const { return dry || failed; }
  scpi_result_t error(int code, const char *text);

 private:
  scpi_t ctx;
  char buffer[1];
  scpi_error_t queue[8];
};
