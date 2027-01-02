// What is specific to the supplies. They share their registers and differ in how many digits these hold. Only supply.cpp knows
// about that: everywhere else volts are x100 and amps x1000, as in an RK6006.
#pragma once
#include <string.h>
#include "board.h"

struct Model {
  uint16_t id;      // 0: not known
  uint8_t amps;     // rated
  uint8_t perVolt;  // the volt registers count in 1/100 V / perVolt
  uint16_t perAmp;  // and the ampere registers in 1/perAmp A
  char name[8];

  bool known() const { return id; }
  double maxAmps() const { return amps + 0.1; }
  double maxOcp() const { return amps + 0.2; }
  uint16_t step() const { return perAmp < 1000 ? 1000 / perAmp : 1; }  // mA
  uint8_t unit() const { return amps > 8 ? 10 : 1; }  // mA: what the chart and logs count in, so that 13 bits are enough
};
const double MAX_OVP = 62.0;

// Exact numbers only: 60125 and 60126 are an RD6012P, whose ampere registers change with a range chosen on its front, and an RD6012H,
// whose output can be above its input. All but the RK6006 come from other projects and were not tried here.
inline Model modelOf(uint16_t id) {
  static const Model ALL[] PROGMEM = {
      {60066, 6, 1, 1000, "RK6006"},  {60061, 6, 1, 1000, "RD6006"},  {60062, 6, 1, 1000, "RD6006"},
      {60065, 6, 10, 10000, "RD6006P"}, {60121, 12, 1, 100, "RD6012"}, {60181, 18, 1, 100, "RD6018"},
      {60185, 18, 10, 1000, "RD6018P"}, {60241, 24, 1, 100, "RD6024"}, {60301, 30, 1, 100, "RD6030"}};
  for (const Model &one : ALL) {
    Model m;
    memcpy_P(&m, &one, sizeof m);
    if (m.id == id) return m;
  }
  const Model unknown = {0, 6, 1, 1000, ""};
  return unknown;
}

enum Reg {
  R_ID = 0, R_SERIAL = 1, R_FIRMWARE = 3, R_TEMP_NEG = 4, R_TEMP = 5, R_VSET = 8, R_ISET = 9, R_V = 10, R_I = 11,
  R_P = 12, R_VIN = 14, R_LOCK = 15, R_PROTECT = 16, R_CC = 17, R_ON = 18, R_MAH = 38, R_MWH = 40,
  R_BOOT = 68, R_BUZZ = 69, R_LIGHT = 72, R_OVP = 82, R_OCP = 83, R_MEMORY = 80  // memory n is at 80 + 4n: V, A, OVP, OCP
};

// Highest voltage that is safe to ask for. The supply confirms a voltage from about 1 V below its input upwards, but then
// silently keeps the old one (at 20.08 V in: 19.07 V taken 8 of 8 times, 19.08 V ignored 8 of 8).
// The output itself ends up lower still, about 18.7 V in that case.
const double HEADROOM = 1.05;
inline double maxVoltsFor(double vin) {
  double v = vin - HEADROOM;
  return v < 0 ? 0 : v > 60 ? 60 : v;
}
