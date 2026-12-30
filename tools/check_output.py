"""Tests the output rules on a real board: python3 tools/check_output.py <ip> --nothing-connected
SWITCHES THE OUTPUT ON (3 to 5 V, briefly just below the input voltage; 0.1 A) for about a minute. Disconnect everything from the output first."""
import json, socket, sys, threading, time, urllib.error, urllib.parse, urllib.request

if len(sys.argv) != 3 or sys.argv[2] != "--nothing-connected":
    sys.exit(__doc__)
base = f"http://{sys.argv[1]}/api/"

def call(path, **form):
    data = urllib.parse.urlencode(form).encode() if form else None
    r = urllib.request.Request(base + path, data, {"X-Panel": "1"})
    try:
        return 200, json.load(urllib.request.urlopen(r, timeout=8))
    except urllib.error.HTTPError as e:
        return e.code, e.read().decode()

def state():
    return call("state")[1]

def do(path, **form):
    code, r = call(path, **form)
    assert code == 200, (path, form, code, r)
    return r

def wait_off(limit):
    start = time.time()
    while time.time() - start < limit:
        s = state()
        if not s["on"]:
            return time.time() - start, s["why"]
        time.sleep(0.3)
    raise AssertionError(f"still on after {limit} s")

def slow_client():  # sends its request one byte a second
    k = socket.create_connection((sys.argv[1], 80), 5)
    k.sendall(b"POST /api/set HTTP/1.1\r\nHost: x\r\nX-")
    for _ in range(9):
        k.send(b"a")
        time.sleep(1)

def near(x, want):
    return abs(x - want) < 0.1

old, old_steps = state(), call("sequence")[1]
assert old["online"] and not old["on"] and old["ovp"] > 6 and old["vmax"] > 6, "needs: output off, cutoff and input above 6 V"
try:
    for k in range(3):
        do("auto", rule=k, on=0, value=old["auto"][k][1])

    do("set", vset=3.3, iset=0.1)
    assert do("set", on=1)["on"] == 1
    time.sleep(2)
    s = state()
    assert s["on"] and near(s["v"], 3.3), s
    print(f"on: {s['v']} V, {s['i']} A")
    assert near(do("set", vset=4)["vset"], 4)
    time.sleep(1.5)
    assert near(state()["v"], 4), "a live change must reach the output"
    assert do("set", on=0)["on"] == 0 and state()["why"] == 0
    print("off by hand: ok")

    do("auto", rule=0, on=1, value=0.1)  # minutes
    do("set", on=1)
    for _ in range(3):  # must not hold anything up
        threading.Thread(target=slow_client, daemon=True).start()
    t, why = wait_off(12)
    assert why == 1 and 4 < t < 9, (t, why)
    print(f"auto-off by time with three stalled clients, 6 s: went off after {t:.1f} s")
    do("auto", rule=0, on=0, value=old["auto"][0][1])

    do("auto", rule=2, on=1, value=0.05)
    do("set", on=1)
    t, why = wait_off(18)
    assert why == 3 and 8 < t < 14, (t, why)
    print(f"auto-off by low current, 10 s: went off after {t:.1f} s")
    do("auto", rule=2, on=0, value=old["auto"][2][1])

    s = do("sequence", run=1, loop=0, steps="3,0.1,4;5,0.1,4")
    assert s["armed"] and not s["on"]
    time.sleep(5)
    assert not state()["on"], "an approved sequence must wait for the button"
    s = do("set", on=1)
    assert s["on"] and s["seq"][0] == 0 and near(s["vset"], 3), s
    time.sleep(6)
    s = state()
    assert s["on"] and s["seq"][0] == 1 and near(s["v"], 5), s
    t, why = wait_off(8)
    assert why == 4, why
    print("sequence: waited for the button, ran 3 V then 5 V, finished off")

    do("set", on=1)
    do("sequence", run=1, loop=1, steps="3,0.1,3;4,0.1,3")
    s = do("set", vset=3.5)
    assert s["on"] and s["seq"][0] == -1
    time.sleep(4)
    assert near(state()["v"], 3.5)
    print("a manual change stops the sequence: ok")

    s = do("keypad", free=1)
    assert s["released"] and s["on"]
    time.sleep(6)  # it unlocks after 4 to 5 s of silence
    assert call("set", vset=3)[0] == 409 and call("presets")[0] == 409, "must stay silent"
    s = do("keypad", free=0)
    assert s["lock"] == 0, "the keypad was not unlocked"
    time.sleep(2)
    s = state()
    assert s["lock"] == 1 and s["on"] and near(s["v"], 3.5), s
    do("keypad", free=1)
    time.sleep(4)
    assert do("set", on=0)["on"] == 0 and not state()["released"]
    do("auto", rule=0, on=1, value=5)
    do("set", on=1)
    assert call("keypad", free=1)[0] == 409 and state()["on"], "refused while auto-off guards the output"
    do("auto", rule=0, on=0, value=old["auto"][0][1])
    print("keypad: unlocks, output stays on, off works, refused under auto-off: ok")

    do("set", ovp=max(old["ovp"], old["vin"] + 1))
    top = state()["vmax"]
    assert do("set", vset=top)["vset"] == top
    time.sleep(2)
    s = state()
    assert s["on"] and top - 1 < s["v"] <= top + 0.05, s
    print(f"highest setting {top} V: taken, output {s['v']} V")
    code, text = call("set", vset=round(s["vin"] - 0.3, 2))  # the supply confirms this one but ignores it
    s = state()
    assert code == 502 and not s["on"] and s["why"] == 7, (code, text, s["on"], s["why"])
    print("a setting the supply ignores switches off: ok")
    do("set", vset=3.5)
    do("set", on=1)

    code, text = call("set", vset=99)
    s = state()
    assert code == 400 and not s["on"] and s["why"] == 8, (code, text, s["on"], s["why"])
    time.sleep(1.5)
    assert not state()["on"] and state()["v"] < 3.5
    print("a refused command switches off: ok")
finally:
    for _ in range(5):  # off first, whatever happened
        try:
            if call("set", on=0)[0] == 200 and not state()["on"]:
                break
        except OSError:
            pass
        time.sleep(1)
    else:
        print("COULD NOT CONFIRM THE OUTPUT IS OFF. Switch it off on the supply.")
    do("sequence", run=1, loop=0, steps=";".join(",".join(map(str, q)) for q in old_steps))
    do("sequence", run=0)
    for k, (on, value, _) in enumerate(old["auto"]):
        do("auto", rule=k, on=on, value=value)
    do("set", **{k: old[k] for k in ("vset", "iset", "ovp")})
    s = state()
    print("restored, output", "ON" if s["on"] else "off", s["vset"], "V", s["iset"], "A")
print("all output checks passed")
