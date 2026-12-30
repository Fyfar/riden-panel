// Everything specific to the ESP chip and its wiring. Another board changes only this file and storage.cpp.
#pragma once
#ifdef ARDUINO
#include <Arduino.h>

// Wires: D4 -> supply Rx, D7 <- supply Tx, GND. (RK6006 Bluetooth connector, 115200 8N1.)
// Hardware UARTs on purpose: SoftwareSerial at 115200 lost most replies.
inline void lineBegin() {
  Serial.setRxBufferSize(256);
  Serial.begin(115200);
  Serial.setTimeout(300);
  Serial.swap();          // UART0 RX -> D7 (its TX moves to D8, unused)
  Serial1.begin(115200);  // TX only, on D4
}

// Sends a request and waits for exactly len reply bytes.
inline bool lineAsk(const uint8_t *req, size_t n, uint8_t *reply, size_t len) {
  while (Serial.available()) Serial.read();
  Serial1.write(req, n);
  return Serial.readBytes(reply, len) == len;
}
#else  // the tests on a computer provide these
#include <stddef.h>
#include <stdint.h>
unsigned long millis();
bool lineAsk(const uint8_t *req, size_t n, uint8_t *reply, size_t len);
#endif

// millis() for variables where 0 means "never". Not later than millis(), or the difference would wrap around.
inline uint32_t stamp() { return millis() ? millis() : 1; }
