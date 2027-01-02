"""Check a live panel: python3 tools/check_board.py <ip>. Never turns the output on; restores the setpoints."""
import json, gzip, struct, sys, time, urllib.error, urllib.request
from panel import Panel, crc16

p = Panel(sys.argv[1])
s = p.state()
assert s["online"] and s["on"] == 0, "module must be online with its output off"
assert len(s["seq"]) == 6 and s["seq"][4] in (0, 1, 2), s["seq"]
def checksum(steps):  # as the page works it out, to see whether the steps have changed
    return crc16(b"".join(struct.pack("<HHI", round(v * 100), round(i * 1000), round(secs * 1000) << 2 | ["HOLD", "RAMP", "OFF"].index(kind)) for kind, v, i, secs in steps))
SET = ("vset", "iset", "ovp", "ocp")
# A voltage above what the input allows now could not be put back, so it stays untouched.
BACK = SET if s["vset"] <= s["vmax"] else SET[1:]

many = "&".join(f"{k}={'x' * 300}" for k in "abcd")
try:
    urllib.request.urlopen(f"{p.base}/api/sequence?{many}", timeout=8)
    raise AssertionError("a request with 1200 characters must be refused")
except urllib.error.HTTPError as e:
    assert e.code == 413, e.code

p.post("/api/address", address=s["addr"])  # the first time it is stored
s = p.state()
for bad in ("0", "248", "x", "", "1.5", 247 if s["addr"] != 247 else 246):
    code, text = p.post("/api/address", address=bad)
    assert code == 400, (bad, code, text)
assert p.post("/api/address", headers={}, address=1)[0] == 403
time.sleep(1)
e = p.state()
assert e["online"] and e["addr"] == s["addr"] and e["erases"] == s["erases"], e
assert p.post("/api/address", address=s["addr"])[0] == 200 and p.state()["erases"] == s["erases"]
print("wrong addresses refused, the panel works on: ok")

for bad in ("VOLT -1", "VOLT abc", "VOLT", "VOLT NAN", "VOLT 99", "VOLT 99;OUTP ON", "OUTP ON;FOO", "CURR 6.5", "OUTP 2 V",
            "OUTP:PON ON", "*SAV 10", "FOO?", "VOLT 3.3;CURR 9", "SEQ:ADD HOLD,3,1", "SEQ:LIST 3,1,5"):
    code, text = p.scpi(bad)
    assert code == 400 and text.startswith("-"), (bad, code, text)
e = p.state()
assert e["on"] == 0 and all(e[k] == s[k] for k in SET), "a refused line must change nothing"
print("refused lines change nothing: ok")

old = p.get("/api/sequence")
assert len(old) == s["seq"][1] and checksum(old) == s["seq"][5], (old, s["seq"])
try:
    for steps in ([["HOLD", 5, 1, 10], ["RAMP", 12.34, 0.057, 86400], ["OFF", 0, 0, 1.5]], [["RAMP", 15.25, 6.1, 86400]] * 30, []):
        p.steps(steps)
        e = p.state()
        assert p.get("/api/sequence") == steps and e["seq"][1] == len(steps) and e["seq"][5] == checksum(steps), (steps, e["seq"])
        assert p.do("SEQ:COUN?") == str(len(steps)) and p.do("SEQ:STEP?").count(",86400") == sum(q[3] == 86400 for q in steps)
    assert p.scpi("SEQ:RUN")[0] == 400, "nothing to run"
    assert p.scpi("SEQ:CLE;ADD HOLD,1,1,1;ADD HOLD,99,1,1")[0] == 400 and p.get("/api/sequence") == [], "all of a line or nothing"
finally:
    p.steps(old)
assert p.get("/api/sequence") == old and p.state()["seq"][5] == s["seq"][5] and p.state()["on"] == 0
print("sequences of 3, 30 and no steps, the old one is back: ok")
assert p.post("/scpi", {}, cmd="VOLT 3.3")[0] == 403, "request without X-Panel must be refused"
assert p.post("/scpi", {"X-Panel": "1", "Host": "evil.example"}, cmd="VOLT 3.3")[0] == 403, "foreign Host must be refused"

page = urllib.request.urlopen(p.base + "/", timeout=8)
assert gzip.decompress(page.read()).rstrip().endswith(b"</html>")
try:
    urllib.request.urlopen(urllib.request.Request(p.base + "/", headers={"If-None-Match": page.headers["ETag"]}), timeout=8)
    raise AssertionError("unchanged page must answer 304")
except urllib.error.HTTPError as e:
    assert e.code == 304

try:
    for k, v in {"vset": 3.29, "iset": 0.057, "ovp": 15.5 if BACK == SET else s["ovp"] - 0.5, "ocp": 1.234}.items():
        if k not in BACK:
            continue
        assert p.set(**{k: v})[k] == v, k
        time.sleep(1.5)
        assert p.state()[k] == v, k
    p.set(**{k: s[k] for k in BACK})
    presets = p.get("/api/presets")
    print("presets", presets)
    assert len(presets) == 9
    old = dict(zip(SET, presets[8]))
    if BACK != SET:
        print("the set voltage is above the present limit: voltage and memories not tried")
    elif old["vset"] <= s["vmax"] and old["iset"] <= 6.1:  # only touch M9 if it can be put back
        try:
            p.do("*SAV 9")
            now = p.get("/api/presets")
            assert now[8] == [s[k] for k in SET] and now[:8] == presets[:8], now
        finally:
            p.set(**old)
            p.do("*SAV 9")
            assert p.get("/api/presets") == presets, "M9 not restored"
        p.set(vset=3, iset=0.05, ovp=15, ocp=1)
        p.do("*RCL 9")
        e = p.state()
        assert [e[k] for k in SET] == [old["vset"], old["iset"], 15, 1], "*RCL loads voltage and current only"
        print("M9 saved, recalled and restored")
    for k, v in (("light", s["light"] - 1 if s["light"] else 1), ("buzz", 1 - s["buzz"])):
        assert p.set(**{k: v})[k] == v, k
        assert p.set(**{k: s[k]})[k] == s[k], k
finally:
    p.set(**{k: s[k] for k in BACK})
e = p.state()
assert all(e[k] == s[k] for k in SET)
a = len(urllib.request.urlopen(p.base + "/api/history", timeout=8).read())
time.sleep(5)
b = len(urllib.request.urlopen(p.base + "/api/history", timeout=8).read())
assert a % 4 == 0 and (b == 7200 or 16 <= b - a <= 28), (a, b)

def connected():  # asks as somebody who only reads along, which doesn't count as use
    return not json.load(urllib.request.urlopen(p.base + "/api/state", timeout=8))["released"]

if not s["stay"]:
    p.state()
    time.sleep(20)
    assert connected(), "disconnected too early"
    time.sleep(14)
    assert not connected(), "still connected without a page"
    try:
        urllib.request.urlopen(p.base + "/api/presets", timeout=8)
        raise AssertionError("another website must not connect the board")
    except urllib.error.HTTPError as e:
        assert e.code == 409 and not connected(), e.code
    assert p.do("VOLT?") == f"{s['vset']:.2f}" and connected(), "a command connects"
    p.do("SYST:LOC")
    p.state()
    time.sleep(2)
    assert not connected() and p.scpi("MEAS:VOLT?")[0] == 400, "disconnected by hand, an open page must not change that"
    p.do("SYST:REM")
    assert connected()
    print("keypad free 30 s after the last use, a command connects, SYST:LOC stays: ok")
print("all checks passed")
