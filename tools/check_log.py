"""Checks logging on a real board: python3 tools/check_log.py <ip>. Takes a minute, never switches the output on.
It records two short logs, which may take the place of the oldest ones, and deletes them again. Refuses to run while the output is on or a log is running."""
import atexit, sys, time
from panel import SECTOR, Panel, heads, raw, rows_of

p = Panel(sys.argv[1])
USUAL = 1.1  # seconds: one call in ten takes this long over Wi-Fi, with a log or without (180 calls measured)

def ok(name, good, note=""):
    print(f"{name}: {'ok' if good else 'FAILED'} {note}")
    assert good, name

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
ok("name of 29 bytes refused", p.post("/api/log/start", every=1, time=now, name="x" * 29)[0] == 400)
ok("deleting without an id refused", p.post("/api/log/delete")[0] == 400 and p.post("/api/log/delete", id="x")[0] == 400)
ok("start without the time refused", p.post("/api/log/start", every=1)[0] == 400)
ok("other websites refused", all(p.post("/api/log/" + x, headers={}, every=1, time=now)[0] == 403 for x in ("start", "stop", "mark", "delete")))
ok("mark without a log refused", p.post("/api/log/mark")[0] == 409)
ok("wrong sectors refused", all(raw(p, "/api/log/data" + q)[0] == 400 for q in ("", "?sector=250&count=1", "?sector=249&count=2", "?sector=-1&count=1", "?sector=0&count=0", "?sector=0&count=2147483647")))
ok("a log for a sequence that isn't there refused", p.post("/api/log/start", every=1, time=now, sequence=1)[0] == 400)
# Only waits for the output, which stays off. The board's own steps, because loading others would erase flash, which is counted below.
runs = p.scpi("SEQ:RUN")[0] == 200
try:
    if not runs:
        print("SKIPPED: a log with a sequence. The board has no steps, or they don't fit its cutoff and input")
    else:
        ok("it waits with the sequence", p.post("/api/log/start", every=7, time=now, sequence=1)[0] == 200 and p.state()["log"]["waits"] == 7)
finally:
    p.do("SEQ:STOP")
time.sleep(1)
s = p.state()
ok("and is dropped with it", not (s["armed"] or s["on"] or s["log"]["on"] or s["log"]["waits"]))
plain = off_times()
ok("nothing written so far", p.state()["erases"] == before["erases"] and not p.state()["log"]["on"])

atexit.register(p.post, "/api/log/stop")  # also after a failed check
began = time.time()
ok("start", p.post("/api/log/start", every=1, time=now)[0] == 200)
ok("a second one refused", p.post("/api/log/start", every=1, time=now)[0] == 400)
ok("mark", p.post("/api/log/mark")[0] == 200)
logging = off_times()
ok("OUTP OFF as fast as without a log", logging[10] < plain[10] + .05 and logging[-1] < max(plain[-1], USUAL) + .3,
   f"median {plain[10]:.2f} -> {logging[10]:.2f} s, longest {plain[-1]:.2f} -> {logging[-1]:.2f} s")
t = time.time()
size = sum(len(raw(p, f"/api/log/data?sector={n}&count=25")[1]) for n in range(0, 100, 25))
ok("reading 100 sectors while logging", size == 100 * SECTOR, f"{size / 1024 / (time.time() - t):.0f} KB/s")
time.sleep(max(0, began + 35 - time.time()))
rows, events = rows_of(p, p.state()["log"]["id"])
ok("the running log can be read, with what is not saved yet", abs(len(rows) - (time.time() - began)) < 3, f"{len(rows)} rows")
ok("stop", p.post("/api/log/stop")[0] == 200)
time.sleep(3)
s = p.state()
rows, events = rows_of(p, s["log"]["id"])
ok("complete", len(rows) == s["log"]["rows"] and [e[0] & 0x7F for e in events] == [9, 11] and s["log"]["end"] == 1 and not s["log"]["on"], f"{len(rows)} rows, {len(events)} events")
holes = "".join("x" if r[0] & 8 else " " for r in rows).split()
ok("no holes longer than a command takes", max(map(len, holes), default=0) <= 2, f"{sum(map(len, holes))} rows during commands")

ok("a log every 5 s", p.post("/api/log/start", every=5, time=now, name="check é")[0] == 200)
time.sleep(11)
p.post("/api/log/stop")
time.sleep(2)
s = p.state()
ok("two logs", len(rows_of(p, s["log"]["id"])[0]) == 2 and s["log"]["id"] - 1 in heads(p))
ok("the name is kept", "".join(e[2:].rstrip(b"\0").decode() for e in rows_of(p, s["log"]["id"])[1] if e[0] == 0x8E) == "check é")
ok("two erases for two logs", s["erases"] == before["erases"] + 2, f"{s['erases'] - before['erases']}; a setting changed in the minute before counts too")
time.sleep(5)
after = p.state()
ok("nothing written afterwards", after["erases"] == s["erases"])
mine, others = {s["log"]["id"] - 1, s["log"]["id"]}, set(heads(p))
for log in mine:
    ok(f"log {log} deleted", p.post("/api/log/delete", id=log)[0] == 200)
time.sleep(2)
after = p.state()
ok("only these are gone, and nothing was erased", set(heads(p)) == others - mine and after["erases"] == s["erases"], f"{len(others - mine)} others")
ok("settings untouched, output off", all(after[k] == before[k] for k in ("on", "vset", "iset", "ovp", "ocp", "light", "buzz")))
print("free memory", before["heap"], "->", after["heap"])
