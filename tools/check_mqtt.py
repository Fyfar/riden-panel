"""Checks sending a log to an MQTT broker on a real board: python3 tools/check_mqtt.py <ip> [--long]. Never switches the output on.
This script is the broker, so this computer has to be reachable from the board. Records one log, which may take the place of the
oldest one, and takes three minutes; with --long another 25 with nothing but failures. MQTT has to be off on the board: a saved
password can't be read back, so it couldn't be restored."""
import json, re, socket, struct, sys, threading, time
from panel import Panel, raw, rows_of

p, LONG = Panel(sys.argv[1]), "--long" in sys.argv
KEYS = {"log", "row", "time", "mode", "v", "vmin", "vmax", "i", "imin", "imax", "iavg", "pavg", "event", "why", "n", "vset", "iset"}

def ok(name, good, note=""):
    print(f"{name}: {'ok' if good else 'FAILED'} {note}", flush=True)
    assert good, name

class Broker:
    """mode: work, refuse, silent (accepts, never answers) or hangup (after the first message)."""
    def __init__(self):
        self.mode, self.got, self.wrong, self.logins, self.closed, self.open, self.most = "work", [], [], [], 0, 0, 0
        self.server = socket.create_server(("", 0))
        self.port = self.server.getsockname()[1]
        threading.Thread(target=self.accept, daemon=True).start()

    def accept(self):
        while True:
            c = self.server.accept()[0]
            threading.Thread(target=self.serve, args=(c, self.mode), daemon=True).start()

    def serve(self, c, mode):
        self.open += 1
        self.most = max(self.most, self.open)
        try:
            self.packets(c, c.makefile("rb"), mode)
        except (OSError, EOFError):
            pass
        except Exception as e:  # noqa: BLE001 - whatever is wrong with a packet has to fail the check
            self.wrong.append(repr(e))
        c.close()
        self.open -= 1
        self.closed += 1

    def packets(self, c, f, mode):
        def take(n):
            b = f.read(n)
            if len(b) < n:
                raise EOFError
            return b
        while True:
            head, size, shift = take(1)[0], 0, 0
            while True:
                b = take(1)[0]
                size |= (b & 127) << shift
                shift += 7
                if b < 128:
                    break
            body = take(size)
            if head == 0x10:
                assert body[:7] == b"\0\4MQTT\4" and body[7] == 0xC2, body[:12]
                parts, at = [], 10
                while at < size:
                    n = struct.unpack_from(">H", body, at)[0]
                    parts.append(body[at + 2:at + 2 + n].decode())
                    at += 2 + n
                self.logins.append(parts)
                if mode == "silent":
                    continue
                c.sendall(b"\x20\2\0" + (b"\5" if mode == "refuse" else b"\0"))
                if mode == "refuse":
                    return
                order = b"\0\7bench/xDISP:BRIG 0"  # a broker that tries to give orders
                c.sendall(bytes([0x30, len(order)]) + order)
            elif head == 0x30:
                n = struct.unpack_from(">H", body)[0]
                self.got.append((body[2:2 + n].decode(), json.loads(body[2 + n:]), body))
                if mode == "hangup":
                    return
            elif head == 0xC0:
                assert size == 0
                c.sendall(b"\xd0\0")
            elif head == 0xE0:
                assert size == 0
                return
            else:
                raise ValueError(f"packet {head:#x}")  # only these four, and above all no SUBSCRIBE

def off_times():
    out = []
    for _ in range(20):  # with 10 the median is off by chance now and then
        t = time.time()
        p.do("OUTP OFF")
        out.append(time.time() - t)
    return sorted(out)

def until(what, seconds):
    end = time.time() + seconds
    while time.time() < end:
        if what():
            return True
        time.sleep(.2)
    return False

def save(**form):
    return p.post("/api/mqtt", **{"host": me, "port": broker.port, "user": "bench", "pass": "secret-1", "prefix": "bench/a", **form})

def status(want, seconds):
    return until(lambda: p.state()["mqtt"] == want, seconds)

def as_json(log, start, every, row, slot):
    """What a row from the board's log has to look like."""
    out = {"log": log, "row": row, "time": start + (row + 1) * every}
    kind, bits = slot[0], int.from_bytes(slot, "little") >> 16
    if kind & 8:
        return {**out, "mode": "keypad" if kind & 16 else "none"}
    vmin, v, vmax, imin, i, imax, iavg = (bits >> 13 * k & 0x1FFF for k in range(7))
    return {**out, "mode": "off" if not kind & 1 else "CC" if kind & 2 else "CV", "v": v / 100, "vmin": vmin / 100, "vmax": vmax / 100,
            "i": i / 1000, "imin": imin / 1000, "imax": imax / 1000, "iavg": iavg / 1000, "pavg": (bits >> 91 & 0xFFFF) / 100}

before = p.state()
assert before["online"] and not before["on"] and not before["log"]["on"], "the output is on, a log is running or the supply is silent"
assert not p.get("/api/mqtt")["host"], "MQTT is set up on this board. Note its settings, clear the broker in Settings and enter them again afterwards"
broker = Broker()
with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as probe:
    probe.connect((sys.argv[1], 80))
    me = probe.getsockname()[0]

try:
    for name, bad in {"host": "a b", "port": "0", "user": 'a"b', "pass": "a\\b", "prefix": "a/#"}.items():
        ok(f"wrong {name} refused", save(**{name: bad})[0] == 400)
    ok("other websites refused", p.post("/api/mqtt", headers={}, host="x")[0] == 403)
    ok("nothing saved so far", p.state()["erases"] == before["erases"] and not p.get("/api/mqtt")["host"])
    ok("saved", save()[0] == 200 and p.state()["erases"] == before["erases"] + 1)
    ok("saving tries the broker", status(2, 12), "if not: does this computer's firewall let the board in?")
    ok("the same again writes nothing", save()[0] == 200 and p.state()["erases"] == before["erases"] + 1)
    ok("the password stays on the board", p.get("/api/mqtt")["pass"] is True and b"secret-1" not in raw(p, "/api/mqtt")[1] + raw(p, "/api/state")[1])
    ok("another port needs the password", p.post("/api/mqtt", host=me, port=1, user="bench", prefix="bench/a")[0] == 400)
    broker.mode = "refuse"
    ok("a refused login is told after saving", save()[0] == 200 and status(4, 12))
    broker.mode = "silent"
    ok("so is a silent broker", save()[0] == 200 and status(3, 14))
    broker.mode = "work"
    ok("so is an address without an answer", save(host="192.0.2.1")[0] == 200 and status(3, 14))
    ok("the right address works at once after it", save()[0] == 200 and status(2, 5))
    ok("trying publishes nothing and ends", until(lambda: broker.open == 0, 5) and not broker.got)
    n = len(broker.logins)
    plain = off_times()
    ok("no connection without a log", len(broker.logins) == n and broker.open == 0)

    def fast(case):
        t = off_times()
        ok(f"OUTP OFF as fast, {case}", t[10] < plain[10] + .05 and t[-1] < max(plain[-1], 1.1) + .3,  # 1.1: see check_log.py
           f"median {plain[10]:.2f} -> {t[10]:.2f} s, longest {plain[-1]:.2f} -> {t[-1]:.2f} s")

    now = int(time.time())
    ok("log started", p.post("/api/log/start", every=1, time=now)[0] == 200)
    ok("connected", status(2, 10))
    ok("login", broker.logins[0][0].startswith("riden-") and broker.logins[0][1:] == ["bench", "secret-1"])
    p.post("/api/log/mark")
    fast("sending")
    time.sleep(3)
    good = [m["row"] for topic, m, _ in broker.got if topic == "bench/a/log"]
    ok("every row while connected", len(good) > 4 and good == list(range(good[0], good[0] + len(good))), f"{len(good)} rows")

    broker.mode = "hangup"
    ok("a broker that hangs up is noticed", save(prefix="bench/c")[0] == 200 and status(3, 15))
    broker.mode = "refuse"
    ok("refused login is reported", status(4, 25))
    fast("refused")
    broker.mode, n = "silent", len(broker.logins)
    ok("a silent broker is given up", until(lambda: len(broker.logins) > n, 20) and until(lambda: broker.open == 0, 15))
    ok("closed port", save(port=1)[0] == 200 and status(3, 15))
    fast("closed port")
    ok("address without an answer", save(host="192.0.2.1")[0] == 200)
    fast("no answer")
    if LONG:
        save()
        for k in range(100):
            broker.mode, n = ("hangup", "refuse", "silent")[k % 3], len(broker.logins)
            ok(f"failure {k + 1}, {broker.mode}", until(lambda n=n: len(broker.logins) > n, 40) and p.state()["uptime"] > before["uptime"])
    broker.mode, n = "work", len(broker.got)
    save(prefix="bench/b")
    ok("back within a minute", status(2, 60))
    time.sleep(4)
    ok("stopped", p.post("/api/log/stop")[0] == 200)
    ok("connection closed after the end", until(lambda: broker.open == 0, 10) and p.state()["mqtt"] == 0)
    time.sleep(2)

    s = p.state()
    log, (rows, events) = s["log"]["id"], rows_of(p, s["log"]["id"])
    sent = [m for topic, m, _ in broker.got if topic.endswith("/log")]
    ok("rows equal the log", all(m == as_json(log, now, 1, m["row"], rows[m["row"]]) for m in sent), f"{len(sent)} of {len(rows)} sent")
    ok("each row once, in order", all(a["row"] < b["row"] for a, b in zip(sent, sent[1:])))
    ends = [(k, m) for k, (topic, m, _) in enumerate(broker.got) if m.get("event") == "end"]
    ok("one end, at the end", len(ends) == 1 and ends[0][0] == len(broker.got) - 1 and ends[0][1]["why"] == "user" and broker.got[-1][0] == "bench/b/event")
    ok("the mark", [m["n"] for _, m, _ in broker.got if m.get("event") == "mark"] == [1])
    holes = "".join("x" if r[0] & 8 else " " for r in rows).split()
    ok("no holes in the log longer than a command takes", max(map(len, holes), default=0) <= 2 and abs(len(rows) - (time.time() - now)) < 10, f"{len(rows)} rows")
    ok("only the packets a producer needs", not broker.wrong, broker.wrong[:3])
    ok("one connection at a time", broker.most == 1)
    ok("nothing private", all(set(m) <= KEYS for _, m, _ in broker.got) and not any(re.search(rb"(?<!\d)%d(?!\d)" % s["sn"], b) for _, _, b in broker.got))
finally:
    p.post("/api/log/stop")
    p.post("/api/mqtt", host="")
time.sleep(3)
after = p.state()
ok("no restart", after["uptime"] > before["uptime"])
ok("MQTT off again", not p.get("/api/mqtt")["host"])
ok("settings untouched, output off", all(after[k] == before[k] for k in ("on", "vset", "iset", "ovp", "ocp", "light", "buzz")))
print("free memory", before["heap"], "->", after["heap"])
