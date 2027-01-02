"""Tests the output rules on a real board: python3 tools/check_output.py <ip> --nothing-connected
SWITCHES THE OUTPUT ON (3 to 5 V, briefly just below the input voltage; 0.1 A) for about four minutes. Disconnect everything from the output first."""
import json, socket, sys, threading, time, urllib.request
from panel import Panel

if len(sys.argv) != 3 or sys.argv[2] != "--nothing-connected":
    sys.exit(__doc__)
p = Panel(sys.argv[1])
state = p.state

def wait_off(limit):
    start = time.time()
    while time.time() - start < limit:
        s = state()
        if not s["on"]:
            return time.time() - start, s["why"]
        time.sleep(0.3)
    raise AssertionError(f"still on after {limit} s")

def slow_client():  # sends its request one byte a second
    k = socket.create_connection((p.ip, 80), 5)
    k.sendall(b"POST /scpi HTTP/1.1\r\nHost: x\r\nX-")
    for _ in range(9):
        k.send(b"a")
        time.sleep(1)

def near(x, want):
    return abs(x - want) < 0.1

old, old_steps = state(), p.get("/api/sequence")
assert old["online"] and not old["on"] and old["ovp"] > 6 and old["vmax"] > 6, "needs: output off, cutoff and input above 6 V"
assert not old["log"]["on"], "a log is running"
logs = []  # recorded here, deleted at the end
try:
    for k in range(3):
        p.rule(k, 0, old["auto"][k][1])

    p.set(vset=3.3, iset=0.1)
    p.do("OUTP ON")
    assert state()["on"] == 1
    time.sleep(2)
    s = state()
    assert s["on"] and near(s["v"], 3.3), s
    print(f"on: {s['v']} V, {s['i']} A")
    assert near(p.set(vset=4)["vset"], 4)
    time.sleep(1.5)
    assert near(state()["v"], 4), "a live change must reach the output"
    p.do("OUTP OFF")
    assert state()["on"] == 0 and state()["why"] == 0
    print("off by hand: ok")

    def press(age):  # as the page switches on, with an uptime in ms that is so old
        return p.scpi("OUTP ON", seen=round(state()["uptime"] * 1000) - age)
    assert press(6000)[0] == 400 and not state()["on"], "a late press must be refused"
    seen = round(state()["uptime"] * 1000)
    p.do("OUTP OFF")
    assert p.scpi("OUTP ON", seen=seen)[0] == 400 and not state()["on"], "a press from before the last off must be refused"
    assert press(0)[0] == 200 and state()["on"]
    print("a press that arrives late or after an off is refused, a fresh one switches on: ok")

    long = "VOLT 3;VOLT 3.3" + ";VOLT 3;VOLT 3.3" * 55  # takes more than a minute
    answer = []
    t = time.time()
    line = threading.Thread(target=lambda: answer.append(p.scpi(long + ";:OUTP ON")))
    line.start()
    time.sleep(2)
    p.do("OUTP OFF")
    t = time.time() - t - 2
    line.join()
    time.sleep(1)
    assert t < 3 and not state()["on"] and answer[0][0] == 502 and "skipped" in answer[0][1], (t, answer)
    print(f"OUTP OFF during a long line: off after {t:.1f} s, the rest of the line was skipped")

    p.rule(0, 1, 0.1)
    p.do("OUTP ON")
    t = time.time()
    code, text = p.post("/scpi", cmd=long + ";:OUTP ON")
    t = time.time() - t
    assert code == 502 and "skipped" in text and t < 9 and not state()["on"] and state()["why"] == 1, (t, code, text)
    print(f"auto-off by time during a long line, 6 s: off after {t:.1f} s")
    p.rule(0, 0, old["auto"][0][1])

    p.rule(0, 1, 0.1)  # minutes
    p.do("OUTP ON")
    for _ in range(3):  # must not hold anything up
        threading.Thread(target=slow_client, daemon=True).start()
    t, why = wait_off(12)
    assert why == 1 and 4 < t < 9, (t, why)
    print(f"auto-off by time with three stalled clients, 6 s: went off after {t:.1f} s")
    p.rule(0, 0, old["auto"][0][1])

    p.rule(2, 1, 0.05)
    p.do("OUTP ON")
    t, why = wait_off(18)
    assert why == 3 and 8 < t < 14, (t, why)
    print(f"auto-off by low current, 10 s: went off after {t:.1f} s")
    p.rule(2, 0, old["auto"][2][1])

    p.do("SEQ:CLE;ADD RAMP,5,0.1,6;ADD HOLD,5,0.1,3;CCST ON;RUN")
    s = state()
    assert s["armed"] and not s["on"]
    time.sleep(3)
    assert not state()["on"], "an approved sequence must wait for the button"
    p.do("OUTP ON")
    s = state()
    assert s["on"] and s["seq"][0] == 0 and s["vset"] < 3, s
    time.sleep(7)
    s = state()
    assert s["on"] and s["seq"][0] == 1 and near(s["v"], 5) and not s["cc"], s
    t, why = wait_off(6)
    assert why == 4, why
    p.do("SEQ:CCST OFF")
    print("ramp: waited for the button, rose from 0 V to 5 V with stop on CC, finished off")

    p.do("SEQ:CLE;ADD HOLD,3,0.1,4;ADD OFF,5;ADD HOLD,5,0.1,5;RUN")
    p.do("OUTP ON")
    time.sleep(7)
    s = state()
    assert not s["on"] and s["seq"][0] == 1, s
    time.sleep(5)
    s = state()
    assert s["on"] and s["seq"][0] == 2 and near(s["vset"], 5), s
    t, why = wait_off(9)
    assert why == 4, why
    p.do("SEQ:RUN;:OUTP ON")
    time.sleep(7)
    assert not state()["on"]
    p.do("OUTP OFF")
    time.sleep(7)
    s = state()
    assert not s["on"] and s["seq"][0] == -1, s
    print("off step: went off, came back on at 5 V, and stayed off after OUTP OFF")

    def logged(end):
        """Starts two steps of 3 s with a log for them."""
        p.do(f"SEQ:CLE;ADD HOLD,3,0.1,3;ADD HOLD,4,0.1,3;RUN {end}")
        code, text = p.post("/api/log/start", every=1, time=int(time.time()), sequence=1, name=f"check {end}")
        assert code == 200, text
        p.do("OUTP ON")
        time.sleep(2)
        s = state()
        assert s["on"] and s["log"]["on"] and not s["log"]["waits"], s
        logs.append(s["log"]["id"])

    def log_over():
        time.sleep(3)
        s = state()
        assert not s["log"]["on"] and s["log"]["end"] == 6 and s["log"]["rows"] >= 4, s["log"]
        return s

    logged("ONCE")
    t, why = wait_off(10)
    assert why == 4, why
    log_over()
    logged("KEEP")
    time.sleep(7)
    s = log_over()
    assert s["on"] and s["seq"][0] == -1 and near(s["vset"], 4) and near(s["v"], 4), s
    p.do("OUTP OFF")
    logged("LOOP")
    time.sleep(8)
    s = state()
    assert s["on"] and s["seq"][0] >= 0 and s["log"]["on"], s
    p.do("OUTP OFF")
    assert not log_over()["on"]
    print("sequence with a log: turned off, stayed on at 4 V, repeated; each log ended with it")

    p.do("SEQ:CLE;ADD HOLD,3,0.1,3;ADD OFF,2;ADD HOLD,5,0.1,3;ADD HOLD,0,0.005,9;CCST ON;RUN;:OUTP ON")  # at 0 V it always reports CC, taken at 5 mA
    time.sleep(9)
    assert state()["seq"][0] in (2, 3), "rising voltage must not count as CC"
    t, why = wait_off(7)
    assert why == 9, why
    p.do("SEQ:CCST OFF")
    print("stop on CC: ran on while the voltage rose, stopped at 0 V")

    p.set(vset=0, iset=0.1)
    p.do("OUTP ON")
    time.sleep(1)
    assert p.do("OUTP:MODE?") == "CV", "without current, CC above 5 mA means nothing"
    p.set(iset=0.005)
    assert p.do("OUTP:MODE?") == "CC", "at 5 mA the supply's word is taken"
    p.do("OUTP OFF")
    p.set(vset=3.3, iset=0.1)
    print("CC at 0 V: not shown at 100 mA, shown at 5 mA")

    p.do("OUTP ON")
    p.do("SEQ:CLE;ADD HOLD,3,0.1,3;ADD HOLD,4,0.1,3;RUN LOOP")
    s = p.set(vset=3.5)
    assert s["on"] and s["seq"][0] == -1
    time.sleep(4)
    assert near(state()["v"], 3.5)
    print("a manual change stops the sequence: ok")

    p.do("SYST:LOC")
    s = state()
    assert s["released"] and s["on"]
    time.sleep(6)  # it unlocks after 4 to 5 s of silence
    assert p.scpi("VOLT 3")[0] == 400, "must stay silent"
    assert p.do("SYST:REM;KLOC?") == "0", "the keypad was not unlocked"
    time.sleep(2)
    s = state()
    assert s["lock"] == 1 and s["on"] and near(s["v"], 3.5), s
    time.sleep(36)  # nobody uses the board
    with urllib.request.urlopen(p.base + "/api/state", timeout=8) as r:
        assert json.load(r)["released"], "still connected without a page"
    s = state()
    time.sleep(1)
    s = state()
    assert not s["released"] and s["on"] and near(s["v"], 3.5), s
    print("page closed and opened again with the output on: it stays on: ok")
    p.do("SYST:LOC")
    time.sleep(4)
    p.do("OUTP OFF")
    assert state()["on"] == 0 and not state()["released"]
    p.rule(0, 1, 5)
    p.do("OUTP ON")
    assert p.scpi("SYST:LOC")[0] == 400 and state()["on"], "refused while auto-off guards the output"
    p.rule(0, 0, old["auto"][0][1])
    print("keypad: unlocks, output stays on, off works, refused under auto-off: ok")

    p.set(ovp=max(old["ovp"], old["vin"] + 1))
    top = state()["vmax"]
    assert p.set(vset=top)["vset"] == top
    time.sleep(2)
    s = state()
    assert s["on"] and top - 1 < s["v"] <= top + 0.05, s
    print(f"highest setting {top} V: taken, output {s['v']} V")
    code, text = p.scpi(f"VOLT {s['vmax'] + 0.2:.2f}")
    assert code == 400 and state()["on"], (code, text)
    p.set(vset=3.5)
    p.do("OUTP ON")

    for line in ("VOLT 99;OUTP OFF", "OUTP OFF;FOO", "VOLT 4;CURR"):
        code, text = p.scpi(line)
        assert code == 400 and state()["on"] and near(state()["vset"], 3.5), (line, code, text)
    print("a refused line changes nothing, the output stays on: ok")
    p.do("OUTP OFF")

    # the same over TCP, as scripts do it
    p.post("/api/port", on=1)
    time.sleep(0.5)
    with socket.create_connection((p.ip, 5025), 5) as k:
        k.settimeout(5)
        f = k.makefile("rw", newline="\n")
        def ask(line):
            f.write(line + "\n")
            f.flush()
            return f.readline().strip()
        assert ask("*IDN?").startswith("Riden,RK6006,"), "no identification"
        f.write("VOLT 99;OUTP ON\n")
        assert ask("SYST:ERR?").startswith("-222,") and ask("SYST:ERR?").startswith("0,") and ask("OUTP?") == "0"
        assert ask("VOLT 4;OUTP ON;*OPC?") == "1"
        time.sleep(1.5)
        t = time.time()
        v = float(ask("MEAS:VOLT?"))
        t = time.time() - t
        assert near(v, 4) and ask("OUTP?") == "1", v
        f.write("OUTP OFF\n")
        assert ask("OUTP?;OUTP:MODE?") == "0;OFF"
        print(f"port 5025: ok, a fresh reading takes {t:.2f} s")
    p.post("/api/port", on=0)
    time.sleep(0.5)
    try:
        socket.create_connection((p.ip, 5025), 2).close()
        raise AssertionError("port 5025 must be closed again")
    except OSError:
        print("port 5025 closes again: ok")
finally:
    off = False
    for _ in range(5):  # off first, whatever happened
        try:
            off = p.scpi("OUTP OFF")[0] == 200 and not state()["on"]
            if off:
                break
        except OSError:
            pass
        time.sleep(1)
    else:
        print("COULD NOT CONFIRM THE OUTPUT IS OFF. Switch it off on the supply.")
    p.scpi("SEQ:STOP")
    if off:  # or this would set the first step on a live output
        p.scpi(f"SEQ:RUN {'LOOP' if old['seq'][4] == 1 else 'ONCE'};STOP")  # what the page offers for the next run
    for log in logs:
        p.post("/api/log/delete", id=log)
    p.scpi(f"SEQ:CCST {old['seq'][3]}")
    p.steps(old_steps)
    p.post("/api/port", on=int(old["port"]))
    for k, (on, value, _) in enumerate(old["auto"]):
        p.rule(k, on, value)
    p.set(**{k: old[k] for k in ("vset", "iset", "ovp")})
    s = state()
    print("restored, output", "ON" if s["on"] else "off", s["vset"], "V", s["iset"], "A")
print("all output checks passed")
