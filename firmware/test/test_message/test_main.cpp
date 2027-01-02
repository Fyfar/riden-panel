// What goes to an MQTT broker, byte by byte: pio test -e native
#include <string>
#include "../sim.h"
#include "../../src/message.h"

void tearDown() {}

static Supply s;
static Control c(s);
static uint8_t out[MESSAGE];

static LogSlot event(LogEvent type, uint16_t value = 0) {
  LogSlot e;
  e.kind = 0x80 | type;
  e.event = {value, 7, 1200, 2000, 1201, 1503};
  return e;
}
// Topic and JSON of a slot, after checking the head of the packet.
static uint8_t unit = 1;
static std::string sent(const LogSlot &slot, uint32_t row = 0, uint32_t id = 12, uint32_t start = 1000, uint16_t every = 5, const char *prefix = "riden") {
  Log log(s, c);
  log.id = id, log.startTime = start, log.every = every, log.unit = unit;
  size_t n = slotPacket(out, sizeof out, prefix, slot, log, row);
  TEST_ASSERT_GREATER_THAN(0, n);
  TEST_ASSERT_EQUAL_HEX8(0x30, out[0]);  // PUBLISH, QoS 0, not retained
  size_t len = out[1] & 127, at = 2;
  if (out[1] & 128) len += out[at++] * 128;
  TEST_ASSERT_EQUAL(n, at + len);
  size_t topic = out[at] << 8 | out[at + 1];
  std::string all(reinterpret_cast<char *>(out) + at + 2, len - 2);
  for (size_t small = 0; small < n; small++) TEST_ASSERT_EQUAL(0, slotPacket(out, small, prefix, slot, log, row));
  return all.substr(0, topic) + " " + all.substr(topic);
}
#define SENT(want, ...) TEST_ASSERT_EQUAL_STRING(want, sent(__VA_ARGS__).c_str())

void rows() {
  LogSlot x;
  x.kind = L_ON | L_CC;
  x.row.v = 1201, x.row.vmin = 1198, x.row.vmax = 1202, x.row.i = 1503, x.row.imin = 1490, x.row.imax = 1510, x.row.iavg = 1501, x.row.pavg = 1803;
  SENT("riden/log {\"log\":12,\"row\":340,\"time\":2705,\"mode\":\"CC\",\"v\":12.01,\"vmin\":11.98,\"vmax\":12.02,\"i\":1.503,\"imin\":1.490,"
       "\"imax\":1.510,\"iavg\":1.501,\"pavg\":18.03}", x, 340);
  unit = 10;
  TEST_ASSERT_TRUE(sent(x).find("\"i\":15.030,\"imin\":14.900,\"imax\":15.100,\"iavg\":15.010,\"pavg\":180.30}") != std::string::npos);
  unit = 1;
  x.kind = L_ON;
  TEST_ASSERT_TRUE(sent(x).find("\"mode\":\"CV\",\"v\"") != std::string::npos);
  x.kind = 0;
  TEST_ASSERT_TRUE(sent(x).find("\"mode\":\"off\",\"v\"") != std::string::npos);
  x.kind = L_NONE;
  SENT("riden/log {\"log\":12,\"row\":0,\"time\":1005,\"mode\":\"none\"}", x);
  x.kind = L_NONE | L_KEYPAD;
  SENT("riden/log {\"log\":12,\"row\":0,\"time\":1005,\"mode\":\"keypad\"}", x);
}
void events() {
  const char *rest = ",\"vset\":12.00,\"iset\":2.000,\"v\":12.01,\"i\":1.503}";
  auto is = [&](const char *want, LogEvent type, uint16_t value = 0) {
    SENT((std::string("riden/event {\"log\":12,\"time\":1007,") + want + rest).c_str(), event(type, value));
  };
  is("\"event\":\"on\"", E_ON);
  is("\"event\":\"off\"", E_OFF, NONE);
  is("\"event\":\"off\",\"why\":\"time\"", E_OFF, RULE_TIME);
  is("\"event\":\"off\",\"why\":\"charge\"", E_OFF, RULE_CHARGE);
  is("\"event\":\"off\",\"why\":\"current\"", E_OFF, RULE_CURRENT);
  is("\"event\":\"off\",\"why\":\"finished\"", E_OFF, FINISHED);
  is("\"event\":\"off\",\"why\":\"restarted\"", E_OFF, RESTARTED);
  is("\"event\":\"off\",\"why\":\"link\"", E_OFF, LINK_LOST);
  is("\"event\":\"off\",\"why\":\"unconfirmed\"", E_OFF, UNCONFIRMED);
  is("\"event\":\"off\",\"why\":\"update\"", E_OFF, UPDATING);
  is("\"event\":\"off\",\"why\":\"cc\"", E_OFF, SEQUENCE_CC);
  is("\"event\":\"trip\",\"why\":\"ovp\"", E_TRIP, 1);
  is("\"event\":\"trip\",\"why\":\"ocp\"", E_TRIP, 2);
  is("\"event\":\"trip\",\"why\":\"other\"", E_TRIP, 9);
  is("\"event\":\"set\"", E_SET);
  is("\"event\":\"step\",\"n\":3", E_STEP, 3);
  is("\"event\":\"silent\"", E_SILENT);
  is("\"event\":\"keypad\"", E_KEYPAD);
  is("\"event\":\"back\"", E_BACK);
  is("\"event\":\"mark\",\"n\":2", E_MARK, 2);
  is("\"event\":\"dropped\",\"n\":40", E_DROPPED, 40);
  is("\"event\":\"cc\"", E_CC);
  is("\"event\":\"cv\"", E_CV);
  is("\"event\":\"end\",\"why\":\"user\"", E_END, END_USER);
  is("\"event\":\"end\",\"why\":\"output\"", E_END, END_OUTPUT);
  is("\"event\":\"end\",\"why\":\"full\"", E_END, END_FULL);
  is("\"event\":\"end\",\"why\":\"update\"", E_END, END_UPDATE);
  is("\"event\":\"end\",\"why\":\"flash\"", E_END, END_FLASH);
  is("\"event\":\"end\",\"why\":\"sequence\"", E_END, END_SEQUENCE);
}
void the_longest_ones_fit() {
  const std::string prefix(35, 'p');
  LogSlot x;
  x.kind = L_ON | L_CC;
  x.row.v = x.row.vmin = x.row.vmax = x.row.i = x.row.imin = x.row.imax = x.row.iavg = 0x1FFF, x.row.pavg = 0xFFFF;
  sent(x, 4294967294u, 4294967295u, 4294967295u, 1, prefix.c_str());
  LogSlot e = event(E_OFF, UNCONFIRMED);
  e.event = {UNCONFIRMED, 4294967295u, 65535, 65535, 65535, 65535};
  sent(e, 0, 4294967295u, 4294967295u, 1, prefix.c_str());
  Mqtt m;
  const std::string host(63, 'h'), user(32, 'u'), pass(64, 'w');
  TEST_ASSERT_NULL(mqttSet(m, host.c_str(), "65535", user.c_str(), pass.c_str(), prefix.c_str()));
  size_t n = connectPacket(out, sizeof out, m, "riden-123456");
  TEST_ASSERT_EQUAL(2 + 10 + 14 + 34 + 66, n);
}
// From the standard, chapters 3.1, 3.12 and 3.14.
void packets() {
  Mqtt m;
  const uint8_t open[] = {0x10, 17, 0, 4, 'M', 'Q', 'T', 'T', 4, 0x02, 0, 60, 0, 5, 'b', 'o', 'a', 'r', 'd'};
  TEST_ASSERT_EQUAL(sizeof open, connectPacket(out, sizeof out, m, "board"));
  TEST_ASSERT_EQUAL_HEX8_ARRAY(open, out, sizeof open);
  strcpy(m.user, "me");
  const uint8_t named[] = {0x10, 21, 0, 4, 'M', 'Q', 'T', 'T', 4, 0x82, 0, 60, 0, 5, 'b', 'o', 'a', 'r', 'd', 0, 2, 'm', 'e'};
  TEST_ASSERT_EQUAL(sizeof named, connectPacket(out, sizeof out, m, "board"));
  TEST_ASSERT_EQUAL_HEX8_ARRAY(named, out, sizeof named);
  strcpy(m.pass, "pw");
  const uint8_t both[] = {0x10, 25, 0, 4, 'M', 'Q', 'T', 'T', 4, 0xC2, 0, 60, 0, 5, 'b', 'o', 'a', 'r', 'd', 0, 2, 'm', 'e', 0, 2, 'p', 'w'};
  TEST_ASSERT_EQUAL(sizeof both, connectPacket(out, sizeof out, m, "board"));
  TEST_ASSERT_EQUAL_HEX8_ARRAY(both, out, sizeof both);
  TEST_ASSERT_EQUAL(0, connectPacket(out, sizeof both - 1, m, "board"));
  TEST_ASSERT_TRUE(PING[0] == 0xC0 && !PING[1] && BYE[0] == 0xE0 && !BYE[1]);
}
void settings() {
  Mqtt m;
  auto no = [&](const char *why, const char *host, const char *port, const char *user, const char *pass, const char *prefix) {
    Mqtt before = m;
    const char *said = mqttSet(m, host, port, user, pass, prefix);
    TEST_ASSERT_TRUE(said && strstr(said, why));
    TEST_ASSERT_EQUAL_MEMORY(&before, &m, sizeof m);
  };
  auto yes = [&](const char *host, const char *port, const char *user, const char *pass, const char *prefix) {
    TEST_ASSERT_NULL(mqttSet(m, host, port, user, pass, prefix));
  };
  TEST_ASSERT_EQUAL(0, m.host[0]);
  yes("192.0.2.5", "1883", "me", "secret", "lab/riden_1-a");
  const std::string h64(64, 'h'), u33(33, 'u'), p65(65, 'p'), t36(36, 't');
  for (const char *host : {"a b", "x:1883", "mqtt://x", "x\"", h64.c_str()}) no("broker must", host, "1883", "me", "x", "riden");
  for (const char *port : {"", "0", "65536", "-1", "18x", "1.5", "999999999999"}) no("port", "x", port, "me", "x", "riden");
  for (const char *user : {"a\"b", "a\\b", "a\nb", "\xC3\xA4", u33.c_str()}) no("user can", "x", "1", user, "x", "riden");
  for (const char *pass : {"a\"b", "a\\b", p65.c_str()}) no("password can", "x", "1", "me", pass, "riden");
  for (const char *prefix : {"", "a/+", "#", "$SYS", "/a", "a/", "a b", t36.c_str()}) no("topic", "x", "1", "me", "x", prefix);
  no("needs a user", "x", "1883", "", "secret", "riden");
  no("password again", "192.0.2.6", "1883", "me", nullptr, "riden");
  no("password again", "192.0.2.5", "1884", "me", nullptr, "riden");
  yes("192.0.2.5", "1883", "you", nullptr, "bench");
  TEST_ASSERT_EQUAL_STRING("secret", m.pass);
  TEST_ASSERT_EQUAL_STRING("bench", m.prefix);
  Mqtt before = m;
  yes("192.0.2.5", "1883", "you", nullptr, "bench");
  TEST_ASSERT_EQUAL_MEMORY(&before, &m, sizeof m);  // so it isn't written to flash again
  yes("192.0.2.5", "1883", "you", "", "bench");
  TEST_ASSERT_EQUAL(0, m.pass[0]);
  yes("192.0.2.5", "1883", "you", "secret", "bench"), yes("192.0.2.6", "1", "", nullptr, "bench");
  TEST_ASSERT_TRUE(!m.pass[0] && !m.user[0]);
  yes("192.0.2.5", "1883", "you", "secret", "bench"), yes("", "", "", nullptr, "");
  TEST_ASSERT_TRUE(!m.host[0] && !m.pass[0] && m.port == 1883);
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(rows);
  RUN_TEST(events);
  RUN_TEST(the_longest_ones_fit);
  RUN_TEST(packets);
  RUN_TEST(settings);
  return UNITY_END();
}
