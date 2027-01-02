// Everything specific to the ESP chip and its wiring. Another board changes only this file.
#pragma once
#ifdef ESP8266
#include <Arduino.h>
#include <ESP8266WiFi.h>
#include <ESP8266mDNS.h>
#include <Updater.h>
#include <coredecls.h>
#include <flash_hal.h>

#define CHIP "esp8266"  // in the firmware file and in /api/state: each chip takes only its own updates

// Callbacks of the network run only while the main program yields, so nothing has to be locked.
struct Turn { Turn() {} };
inline void giveWay() { delay(1); }  // time for the Wi-Fi; without it a page takes three times as long
inline void boardBegin() {}
inline void boardReady() {}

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

// Why the board has started. The numbers are the ESP8266's own, and the page knows them.
struct Start { uint32_t reason, cause, address; };
inline Start startReason() {
  const rst_info *r = ESP.getResetInfoPtr();
  return {r->reason, r->exccause, r->epc1};
}
inline String startText() { return ESP.getResetInfo(); }
inline uint32_t chipId() { return ESP.getChipId(); }
inline uint32_t randomNumber() { return ESP.random(); }
inline uint32_t largestBlock() { return ESP.getMaxFreeBlockSize(); }

inline void updateReset() { Update.runAsync(true), Update.clearError(); }
inline String updateError() { return Update.getErrorString(); }
inline uint32_t imageSum(const uint8_t *data, size_t n, uint32_t sum) { return crc32(data, n, sum); }

const uint32_t TX_DEFAULT = 20;  // dBm
inline void radioBegin(const char *name) {
  WiFi.mode(WIFI_STA);
  WiFi.setSleepMode(WIFI_NONE_SLEEP);
  WiFi.hostname(name);
}
inline void radioPower(int dbm) { WiFi.setOutputPower(dbm == 20 ? 20.5 : dbm); }  // 20.5 is the chip's maximum
inline void radioStarted(int) {}
inline void radioRest() {}
inline bool passwordRefused() { return WiFi.status() == WL_WRONG_PASSWORD; }
const auto OPEN_NETWORK = ENC_TYPE_NONE;

// For port.cpp. None of these waits for the client.
inline bool isThere(WiFiClient &c) { return c.status() == ESTABLISHED; }
inline bool sendAll(WiFiClient &c, const char *data, size_t n) { return int(n) <= c.availableForWrite() && c.write(data, n) == n; }
inline void cutOff(WiFiClient &c) { c.abort(); }
inline void noticeLoss(WiFiClient &c) { c.keepAlive(15, 5, 3); }

#elif defined ARDUINO  // ESP32-C3 and ESP32-S3
#include <Arduino.h>
#include <ESPmDNS.h>
#include <Update.h>
#include <WiFi.h>
#include <esp_partition.h>
#include <esp_rom_crc.h>
#include <esp_task_wdt.h>
#include <esp_wifi.h>
#include <lwip/priv/tcp_priv.h>
#include <lwip/sockets.h>
#include <lwip/tcpip.h>

#if CONFIG_IDF_TARGET_ESP32C3
#define CHIP "esp32c3"
#elif CONFIG_IDF_TARGET_ESP32S3
#define CHIP "esp32s3"
// With two cores Turn alone isn't enough, see Answer in http.cpp: the main program must not run while the network's task is at work.
#if CONFIG_ASYNC_TCP_RUNNING_CORE != ARDUINO_RUNNING_CORE
#error "AsyncTCP has to run on the same core as the main program"
#endif
#else
#error "Only the ESP8266, ESP32-C3 and ESP32-S3 are supported"
#endif

// Here the network's callbacks run in a task of their own and could come in between anywhere. So the main program keeps this lock and lets go
// only in giveWay(), and a callback that touches anything of ours takes it first. Then it is as on an ESP8266.
inline SemaphoreHandle_t turnLock = nullptr;
struct Turn {
  Turn() { xSemaphoreTakeRecursive(turnLock, portMAX_DELAY); }
  ~Turn() { xSemaphoreGiveRecursive(turnLock); }
  Turn(const Turn &) = delete;
};
// The page opens a connection for each request, and the chip remembers each for two minutes after its end. Its table has 16 places, and once it
// was full new requests waited for 3 s. So only the last few are kept; the ESP8266's library does the same by itself.
inline void forgetClosed(void *) {
  int kept = 0;
  for (tcp_pcb *p = tcp_tw_pcbs, *next; p; p = next) {  // the newest first
    next = p->next;
    if (++kept > 4) tcp_abort(p);
  }
}
// Only for the main program, and not while it has a Turn besides its own.
inline void giveWay() {
  xSemaphoreGiveRecursive(turnLock);
  delay(1);
  xSemaphoreTakeRecursive(turnLock, portMAX_DELAY);
  esp_task_wdt_reset();
  static uint32_t last;
  if (millis() - last < 20) return;
  last = millis();
  tcpip_try_callback(forgetClosed, nullptr);  // in the network's own task, which that list belongs to
}
inline void boardBegin() {
  turnLock = xSemaphoreCreateRecursiveMutex();
  xSemaphoreTakeRecursive(turnLock, portMAX_DELAY);
}
inline void boardReady() { enableLoopWDT(); }  // from here on 5 s without it restart the board

// Wires: GPIO4 -> supply Rx, GPIO3 <- supply Tx, GND. Not UART0: the chip prints there when it starts.
inline void lineBegin() {
  Serial1.setRxBufferSize(256);
  Serial1.begin(115200, SERIAL_8N1, 3, 4);
}
inline size_t lineAsk(const uint8_t *req, size_t n, uint8_t *reply, size_t len) {
  while (Serial1.available()) Serial1.read();
  Serial1.write(req, n);
  size_t got = 0;
  for (uint32_t last = millis(); got < len && millis() - last < 300;) {
    if (Serial1.available()) reply[got++] = Serial1.read(), last = millis();
    else giveWay();
  }
  return got;
}

// Addresses count from the start of the partition for files. Nothing outside of it can be reached.
const uint32_t LOG_AT = 0, LOG_SECTORS = 250, SETTINGS_AT[] = {LOG_SECTORS * 4096, (LOG_SECTORS + 1) * 4096};
inline const esp_partition_t *partition() {
  static const esp_partition_t *const p = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_SPIFFS, nullptr);
  return p;
}
inline uint32_t flashSize() { return partition() ? partition()->size : 0; }
inline bool flashErase(uint32_t at) { return partition() && esp_partition_erase_range(partition(), at, 4096) == ESP_OK; }
inline bool flashWrite(uint32_t at, const void *data, size_t n) { return partition() && esp_partition_write(partition(), at, data, n) == ESP_OK; }
inline bool flashRead(uint32_t at, void *data, size_t n) { return partition() && esp_partition_read(partition(), at, data, n) == ESP_OK; }

struct Start { uint32_t reason, cause, address; };
inline Start startReason() {
  switch (esp_reset_reason()) {
    case ESP_RST_POWERON: return {0, 0, 0};
    case ESP_RST_INT_WDT: case ESP_RST_WDT: return {1, 0, 0};
    case ESP_RST_PANIC: return {2, 0, 0};
    case ESP_RST_TASK_WDT: return {3, 0, 0};
    case ESP_RST_SW: return {4, 0, 0};
    case ESP_RST_DEEPSLEEP: return {5, 0, 0};
    case ESP_RST_EXT: return {6, 0, 0};
    case ESP_RST_BROWNOUT: return {7, 0, 0};
    default: return {8, 0, 0};
  }
}
inline String startText() {
  static const char *const TEXT[] = {"Power On", "Hardware Watchdog", "Crash", "Software Watchdog", "Software Restart", "Deep-Sleep Wake", "External System", "Low Voltage", "Unknown"};
  return TEXT[startReason().reason];
}
inline uint32_t chipId() {  // the last three bytes of its MAC address, as on an ESP8266
  uint8_t mac[6] = {};
  esp_efuse_mac_get_default(mac);
  return mac[3] << 16 | mac[4] << 8 | mac[5];
}
inline uint32_t randomNumber() { return esp_random(); }
inline uint32_t largestBlock() { return ESP.getMaxAllocHeap(); }

inline void updateReset() {}  // begin() does it
inline String updateError() { return Update.errorString(); }
inline uint32_t imageSum(const uint8_t *data, size_t n, uint32_t sum) { return ~esp_rom_crc32_be(~sum, data, n); }

const uint32_t TX_DEFAULT = 8;  // some small boards can't connect at all with more, because of their antenna
inline volatile uint8_t refusals = 0;
inline void radioBegin(const char *name) {
  WiFi.setHostname(name);  // before the start, or it has no effect
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);
  // There is no status for a wrong password. The router then breaks off while the keys are exchanged, which can also happen by chance.
  WiFi.onEvent([](arduino_event_id_t, arduino_event_info_t info) {
    const uint8_t why = info.wifi_sta_disconnected.reason;
    if (why == WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT || why == WIFI_REASON_HANDSHAKE_TIMEOUT || why == WIFI_REASON_AUTH_FAIL) refusals = refusals + 1;
  }, ARDUINO_EVENT_WIFI_STA_DISCONNECTED);
}
// In quarters of a dBm. The chip has steps, and the one below 8.5 would be 7.
inline void radioPower(int dbm) { esp_wifi_set_max_tx_power(constrain(dbm * 4, 34, 78)); }
inline void radioStarted(int dbm) {  // after each WiFi.begin()
  refusals = 0;
  WiFi.setAutoReconnect(true);
  radioPower(dbm);
}
inline void radioRest() { WiFi.setAutoReconnect(false); }  // or the library goes on trying, and no scan gets through
inline bool passwordRefused() { return refusals >= 2; }
const auto OPEN_NETWORK = WIFI_AUTH_OPEN;

inline bool isThere(WiFiClient &c) { return c.connected(); }
// write() would wait up to 10 s for a client that doesn't read.
inline bool sendAll(WiFiClient &c, const char *data, size_t n) { return send(c.fd(), data, n, MSG_DONTWAIT) == int(n); }
inline void cutOff(WiFiClient &c) { c.stop(); }
inline void noticeLoss(WiFiClient &c) {
  int idle = 15, every = 5, times = 3;
  c.setSocketOption(IPPROTO_TCP, TCP_KEEPIDLE, &idle, sizeof idle);
  c.setSocketOption(IPPROTO_TCP, TCP_KEEPINTVL, &every, sizeof every);
  c.setSocketOption(IPPROTO_TCP, TCP_KEEPCNT, &times, sizeof times);
}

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
