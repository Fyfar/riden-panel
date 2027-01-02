// The only code that talks to the supply.
#pragma once
#include "board.h"
#include "model.h"

class Supply {
 public:
  // V x100, A x1000, W x100, whatever the supply counts in.
  uint16_t regs[42] = {};  // registers 0..41
  uint16_t prot[2] = {};   // OVP, OCP
  uint16_t opts[6] = {};   // registers 67..72

  // Settings change rarely, so they are read every 10th time or when asked.
  bool poll(bool all = false);
  bool read(uint16_t addr, uint16_t n, uint16_t *out);
  bool write(uint16_t addr, uint16_t val);  // true once the supply has echoed it. To an unknown model only "output off"
  Model model() const { return modelOf(regs[R_ID]); }  // as of the last reading

  uint8_t address = 1;            // as in the supply's own menu
  bool answers(uint8_t at);       // whether there is a supply at another address. Only reads, and changes nothing here

  enum Failure { NO_ANSWER, INCOMPLETE, DAMAGED, WRONG, FAILURES };  // a refusal by the supply is shorter than an answer, so it is INCOMPLETE
  uint32_t asked = 0, failed[FAILURES] = {};  // requests since the start
  uint32_t troubles = 0;                      // how often three in a row have failed
  Failure trouble = NO_ANSWER;                // how the last of those did

  bool online() const { return lastOk && millis() - lastOk < 3000; }
  bool on() const { return regs[R_ON]; }
  // The value of a polled register: 0..41, 67..72, 82 or 83.
  // cppcheck-suppress [arrayIndexOutOfBoundsCond, negativeIndex]
  uint16_t held(uint16_t r) const { return r < 42 ? regs[r] : r < R_OVP ? opts[r - 67] : prot[r - R_OVP]; }
  uint32_t reg32(int i) const { return uint32_t(regs[i]) << 16 | regs[i + 1]; }
  double maxVolts() const { return maxVoltsFor(regs[R_VIN] / 100.0); }
  // What we accept: up to the input itself. It sags under load, and that must not turn a good value into a refused one.
  double acceptVolts() const { return maxVoltsFor(regs[R_VIN] / 100.0 + HEADROOM); }
  uint32_t lastOk = 0;  // millis() of the last good poll, 0 = never

 private:
  bool modbus(uint8_t fn, uint16_t addr, uint16_t val, uint8_t *reply, size_t len);
  void judge(bool ok, Failure how);
  bool haveSlow = false, probing = false;  // probing: another address is tried, where nobody may answer
  uint8_t failedInRow = 0;
  uint8_t count = 0;
};

uint16_t crc16(const uint8_t *p, size_t n);
