// What is specific to the RK6006. Registers: V x100, A x1000.
#pragma once

const double MAX_AMPS = 6.1, MAX_OVP = 62.0, MAX_OCP = 6.2;

enum Reg {
  R_ID = 0, R_SERIAL = 1, R_FIRMWARE = 3, R_TEMP_NEG = 4, R_TEMP = 5, R_VSET = 8, R_ISET = 9, R_V = 10, R_I = 11,
  R_P = 12, R_VIN = 14, R_LOCK = 15, R_PROTECT = 16, R_CC = 17, R_ON = 18, R_MAH = 38, R_MWH = 40,
  R_BOOT = 68, R_BUZZ = 69, R_LIGHT = 72, R_OVP = 82, R_OCP = 83, R_MEMORY = 80  // memory n is at 80 + 4n: V, A, OVP, OCP
};

// Highest voltage the supply's own keypad lets you set: 1 V below the input (measured: 19.08 V at 20.08 V in).
// The output itself ends up a little lower, about 18.6 V in that case.
inline double maxVoltsFor(double vin) { return vin < 1 ? 0 : vin > 61 ? 60 : vin - 1; }
