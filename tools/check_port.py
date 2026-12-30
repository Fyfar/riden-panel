"""Websites must not get at the supply, and scripts must not use up the memory: python3 tools/check_port.py <ip>. Never turns the output on."""
import socket, sys, threading, time, urllib.request
from panel import Panel

p = Panel(sys.argv[1])
s = p.state()
assert s["online"] and not s["on"], "module must be online with its output off"
other = round(s["vset"] - 0.1 if s["vset"] > 1 else s["vset"] + 0.1, 2)

def send(data):
    with socket.create_connection((p.ip, 5025), 5) as k:
        k.settimeout(3)
        try:
            k.sendall(data)
            return k.recv(200)
        except (ConnectionError, socket.timeout):
            return b""

# A website can load this address. It must not pass for a switch-off, which cancels everything that waits.
answers = []
def ask():
    answers.append(p.scpi("MEAS:ALL?"))
def forge():
    urllib.request.urlopen(p.base + "/api/sequence?cmd=OUTP%20OFF", timeout=8).read()
for _ in range(5):
    group = [threading.Thread(target=t) for t in (ask, ask, ask, forge)]
    for t in group:
        t.start()
        time.sleep(0.02)
    for t in group:
        t.join()
cancelled = [a for a in answers if a[0] != 200]
print(f"requests cancelled by a forged switch-off: {len(cancelled)} of {len(answers)}")

p.post("/api/port", on=1)
try:
    time.sleep(0.5)
    assert send(b"*IDN?\n").startswith(b"Riden,"), "a script must still get through"
    for path in ("/", "/" + "x" * 900):
        for body in (f"VOLT {other}\n*IDN?\n", f"\n:VOLT {other};*IDN?\n"):
            answer = send(f"POST {path} HTTP/1.1\r\nHost: {p.ip}:5025\r\nContent-Type: text/plain\r\n\r\n{body}".encode())
            time.sleep(1)
            assert not answer and p.state()["vset"] == s["vset"], ("a browser request got through", len(path), answer)
    assert send(b"*IDN?\n").startswith(b"Riden,"), "a script must still get through afterwards"
    free = p.state()["heap"]
    for _ in range(15):  # scripts that leave without reading their errors
        with socket.create_connection((p.ip, 5025), 5) as k:
            k.settimeout(5)
            k.sendall(b"VOLT 99\n" * 8 + b"*OPC?\n")
            assert k.recv(10) == b"1\n"
        time.sleep(0.1)
    time.sleep(2)
    lost = free - p.state()["heap"]
    print(f"memory lost after 15 careless scripts: {lost} bytes")
    assert not cancelled and lost < 2000
finally:
    p.post("/api/port", on=int(s["port"]))
print("browser requests are dropped, scripts work: ok")
