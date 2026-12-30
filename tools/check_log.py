"""Checks logging on a real board: python3 tools/check_log.py <ip>. Takes a minute, never switches the output on.
It records two short logs, which may take the place of the oldest ones. Refuses to run while the output is on or a log is running."""
import struct, sys, time, urllib.error, urllib.request
from panel import Panel

SECTORS, SECTOR, HEAD = 250, 4096, 32
p = Panel(sys.argv[1])

def ok(name, good, note=""):
    print(f"{name}: {'ok' if good else 'FAILED'} {note}")
    assert good, name

def get(path):
    try:
        return 200, urllib.request.urlopen(p.base + path, timeout=30).read()
    except urllib.error.HTTPError as e:
        return e.code, e.read()

def crc16(data):
    c = 0xFFFF
    for b in data:
        c ^= b
        for _ in range(8):
            c = c >> 1 ^ (0xA001 if c & 1 else 0)
    return c

def heads():
    """Sector number and head of every sector in use, by log."""
    logs, raw = {}, get("/api/log/index")[1]
    assert len(raw) == SECTORS * HEAD
    for n in range(SECTORS):
        h = raw[n * HEAD:][:HEAD]
        magic, sum_, seq, start, rows, every, nth = struct.unpack("<5I2H", h[:24])
        if magic == 0x474F4C52 and sum_ == crc16(h[8:]):
            logs.setdefault(seq - nth, []).append((nth, n, rows, every, start))
    return logs

def read(log):
    """The slots of a log: rows and events."""
    rows, events = [], []
    for _, n, before, _, _ in sorted(heads()[log]):
        assert before == len(rows), "rows are missing"
        data = get(f"/api/log/data?sector={n}&count=1")[1]
        assert len(data) == SECTOR
        for at in range(HEAD, SECTOR, 16):
            slot = data[at:at + 16]
            if slot[0] == 0xFF:
                break
            assert slot[1] == crc16(slot[:1] + b"\0" + slot[2:]) & 0xFF, "damaged"
            (events if slot[0] & 0x80 else rows).append(slot)
    return rows, events

def off_times():
    out = []
    for _ in range(20):
        t = time.time()
        p.do("OUTP OFF")
        out.append(time.time() - t)
    return sorted(out)

before = p.state()
assert before["online"] and not before["on"] and not before["log"]["on"], "the output is on, a log is running or the supply is silent"
now = int(time.time())
for every in ("0", "3601", "-5", "1.5", "abc", ""):
    ok(f"interval {every!r} refused", p.post("/api/log/start", every=every, time=now)[0] == 400)
ok("start without the time refused", p.post("/api/log/start", every=1)[0] == 400)
ok("other websites refused", all(p.post("/api/log/" + x, headers={}, every=1, time=now)[0] == 403 for x in ("start", "stop", "mark")))
ok("mark without a log refused", p.post("/api/log/mark")[0] == 409)
ok("wrong sectors refused", all(get("/api/log/data" + q)[0] == 400 for q in ("", "?sector=250&count=1", "?sector=249&count=2", "?sector=-1&count=1", "?sector=0&count=0", "?sector=0&count=2147483647")))
plain = off_times()
ok("nothing written so far", p.state()["erases"] == before["erases"] and not p.state()["log"]["on"])

began = time.time()
ok("start", p.post("/api/log/start", every=1, time=now)[0] == 200)
ok("a second one refused", p.post("/api/log/start", every=1, time=now)[0] == 400)
ok("mark", p.post("/api/log/mark")[0] == 200)
logging = off_times()
ok("OUTP OFF as fast as without a log", logging[10] < plain[10] + .05 and logging[-1] < plain[-1] + .3,
   f"median {plain[10]:.2f} -> {logging[10]:.2f} s, longest {plain[-1]:.2f} -> {logging[-1]:.2f} s")
t = time.time()
size = sum(len(get(f"/api/log/data?sector={n}&count=25")[1]) for n in range(0, 100, 25))
ok("reading 100 sectors while logging", size == 100 * SECTOR, f"{size / 1024 / (time.time() - t):.0f} KB/s")
time.sleep(max(0, began + 35 - time.time()))
rows, events = read(p.state()["log"]["id"])
ok("the running log can be read, with what is not saved yet", abs(len(rows) - (time.time() - began)) < 3, f"{len(rows)} rows")
ok("stop", p.post("/api/log/stop")[0] == 200)
time.sleep(3)
s = p.state()
rows, events = read(s["log"]["id"])
ok("complete", len(rows) == s["log"]["rows"] and [e[0] & 0x7F for e in events] == [9, 11] and s["log"]["end"] == 1 and not s["log"]["on"], f"{len(rows)} rows, {len(events)} events")
holes = "".join("x" if r[0] & 8 else " " for r in rows).split()
ok("no holes longer than a command takes", max(map(len, holes), default=0) <= 2, f"{sum(map(len, holes))} rows during commands")

ok("a log every 5 s", p.post("/api/log/start", every=5, time=now)[0] == 200)
time.sleep(11)
p.post("/api/log/stop")
time.sleep(2)
s = p.state()
ok("two logs", len(read(s["log"]["id"])[0]) == 2 and s["log"]["id"] - 1 in heads())
ok("two erases for two logs", s["erases"] == before["erases"] + 2)
time.sleep(5)
after = p.state()
ok("nothing written afterwards", after["erases"] == s["erases"])
ok("settings untouched, output off", all(after[k] == before[k] for k in ("on", "vset", "iset", "ovp", "ocp", "light", "buzz")))
print("free memory", before["heap"], "->", after["heap"])
