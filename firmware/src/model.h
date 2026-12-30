// What is specific to the RK6006. Registers: V x100, A x1000.
#pragma once

const double MAX_AMPS = 6.1, MAX_OVP = 62.0, MAX_OCP = 6.2;

enum Reg {
  R_ID = 0, R_SERIAL = 1, R_FIRMWARE = 3, R_TEMP_NEG = 4, R_TEMP = 5, R_VSET = 8, R_ISET = 9, R_V = 10, R_I = 11,
  R_P = 12, R_VIN = 14, R_LOCK = 15, R_PROTECT = 16, R_CC = 17, R_ON = 18, R_MAH = 38, R_MWH = 40,
  R_BOOT = 68, R_BUZZ = 69, R_LIGHT = 72, R_OVP = 82, R_OCP = 83, R_MEMORY = 80  // memory n is at 80 + 4n: V, A, OVP, OCP
};

// Highest reachable output for an input voltage (formula from dzwer/RK6006-Python-Module).
inline double maxVoltsFor(double vin) {
  double v = vin / 1.1 - 1.5;
  return v < 0 ? 0 : v > 60 ? 60 : v;
}
