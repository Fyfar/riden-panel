#include "state.h"
#include <math.h>
#include <stdio.h>
#include "decimals.h"

// web/src/api.ts describes the fields.
int stateJson(char (&out)[STATE_SIZE], const Supply &s, const Control &c, const Log &log, const Board &b) {
  const uint16_t *r = s.regs;
  auto yes = [](bool x) { return x ? "true" : "false"; };
  return snprintf_P(out, sizeof out,
             PSTR("{\"online\":%s,\"on\":%d,\"v\":" F100 ",\"i\":" F1000 ",\"p\":" F100 ",\"vset\":" F100 ",\"iset\":" F1000 ","
                  "\"ovp\":" F100 ",\"ocp\":" F1000 ",\"vin\":" F100 ",\"vmax\":%.2f,\"temp\":%d,\"ah\":" F1000 ",\"wh\":" F1000 ","
                  "\"cc\":%d,\"protect\":%d,\"lock\":%d,\"ton\":%lu,\"boot\":%d,\"buzz\":%d,\"light\":%d,"
                  "\"model\":%u,\"name\":\"%s\",\"imax\":%.1f,\"step\":%u,\"fw\":" F100 ",\"sn\":%lu,\"chip\":\"%s\",\"ver\":\"%s\",\"ip\":\"%s\",\"rssi\":%d,\"uptime\":" F1000 ",\"heap\":%lu,\"erases\":%lu,\"reset\":\"%s\","
                  "\"auto\":[[%d,%.3f,%.3f],[%d,%.3f,%.3f],[%d,%.3f,%.3f]],\"seq\":[%d,%u,%.0f,%d,%d,%u],\"armed\":%s,\"released\":%s,\"stay\":%s,\"port\":%s,"
                  "\"setup\":\"%s\",\"setupPass\":\"%s\",\"tx\":%d,\"txFull\":%s,\"why\":%d,"
                  "\"log\":{\"on\":%s,\"id\":%lu,\"every\":%u,\"start\":%lu,\"rows\":%lu,\"room\":%lu,\"marks\":%u,\"end\":%d,\"waits\":%u},\"mqtt\":%d,\"addr\":%u,\"ev\":%lu}"),
             yes(s.online()), r[R_ON], X100(r[R_V]), X1000(r[R_I]), X100(s.reg32(R_P)), X100(r[R_VSET]), X1000(r[R_ISET]),
             X100(s.prot[0]), X1000(s.prot[1]), X100(r[R_VIN]), s.maxVolts(), r[R_TEMP_NEG] ? -r[R_TEMP] : r[R_TEMP],
             X1000(s.reg32(R_MAH)), X1000(s.reg32(R_MWH)),
             r[R_CC], r[R_PROTECT], r[R_LOCK], (unsigned long)c.secondsOn(), s.held(R_BOOT), s.held(R_BUZZ), s.held(R_LIGHT),
             r[R_ID], s.model().name, s.model().maxAmps(), s.model().step(), X100(r[R_FIRMWARE]), (unsigned long)s.reg32(R_SERIAL), b.chip, b.version, b.ip, b.rssi,
             X1000(b.uptime), (unsigned long)b.heap, (unsigned long)b.erases, b.reset,
             c.saved.ruleOn[0], c.saved.ruleVal[0], c.progress[0], c.saved.ruleOn[1], c.saved.ruleVal[1], c.progress[1],
             c.saved.ruleOn[2], c.saved.ruleVal[2], c.progress[2], c.step, unsigned(c.seq.count), fmax(0, c.secondsLeft()), c.saved.stopOnCc, c.atEnd, c.seq.sum(),
             yes(c.armed), yes(c.released), yes(c.saved.stayConnected), yes(c.saved.scpiPort), b.setup, b.setupPass, b.tx, yes(b.txFull), c.why,
             yes(log.running()), (unsigned long)log.id, log.every, (unsigned long)log.startTime, (unsigned long)log.rows,
             (unsigned long)log.room(), log.marks, log.ended, log.waits(), b.mqtt, s.address, (unsigned long)c.events.changes);
}
