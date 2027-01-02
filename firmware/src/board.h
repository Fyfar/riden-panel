// Everything specific to the ESP chip and its wiring. Another board changes only this file and storage.cpp.
#pragma once
#ifdef ARDUINO
#include <Arduino.h>
#include <flash_hal.h>

// Wires: D4 -> supply Rx, D7 <- supply Tx, GND. (RK6006 Bluetooth connector, 115200 8N1.)
// Hardware UARTs on purpose: SoftwareSerial at 115200 lost most replies.
inline void lineBegin() {
  Serial.setRxBufferSize(256);
  Serial.begin(115200);
  Serial.setTimeout(300);
  Serial.swap();          // UART0 RX -> D7 (its TX moves to D8, unused)
  Serial1.begin(115200);  // TX only, on D4
}

// Sends a request and waits for len reply bytes. Returns how many came.
inline size_t lineAsk(const uint8_t *req, size_t n, uint8_t *reply, size_t len) {
  while (Serial.available()) Serial.read();
  Serial1.write(req, n);
  return Serial.readBytes(reply, len);
}

// The log's part of the flash: what the linker sets aside for files, and nothing else uses.
const uint32_t LOG_AT = FS_PHYS_ADDR, LOG_SECTORS = 250;
static_assert(LOG_SECTORS * 4096 <= 0xFA000, "the log would reach the settings");
// The two sectors for the settings, see twice.h. Versions up to 0.4.0 used only the second. The first was free: it lies behind the log,
// and an update ends before the log.
const uint32_t SETTINGS_AT[] = {uint32_t(EEPROM_start) - 0x40200000 - 4096, uint32_t(EEPROM_start) - 0x40200000};
inline uint32_t flashSize() { return ESP.getFlashChipRealSize(); }
// Addresses and lengths in multiples of 4, data aligned to 4.
inline bool flashErase(uint32_t at) { return ESP.flashEraseSector(at / 4096); }
inline bool flashWrite(uint32_t at, const void *data, size_t n) { return ESP.flashWrite(at, static_cast<const uint32_t *>(data), n); }
inline bool flashRead(uint32_t at, void *data, size_t n) { return ESP.flashRead(at, static_cast<uint32_t *>(data), n); }
#else  // the tests on a computer provide these
#include <stddef.h>
#include <stdint.h>
#define PROGMEM
#define PSTR(text) text
#define vsnprintf_P vsnprintf
#define snprintf_P snprintf
#define memcpy_P memcpy
unsigned long millis();
size_t lineAsk(const uint8_t *req, size_t n, uint8_t *reply, size_t len);
const uint32_t LOG_AT = 0x300000, LOG_SECTORS = 250, SETTINGS_AT[] = {0x3FA000, 0x3FB000};
uint32_t flashSize();
bool flashErase(uint32_t at);
bool flashWrite(uint32_t at, const void *data, size_t n);
bool flashRead(uint32_t at, void *data, size_t n);
#endif

// millis() for variables where 0 means "never". Not later than millis(), or the difference would wrap around.
inline uint32_t stamp() { return millis() ? millis() : 1; }
