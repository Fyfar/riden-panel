"""Websites must not get at the supply, and scripts must not use up the memory: python3 tools/check_port.py <ip>. Never turns the output on."""
import socket, struct, sys, threading, time
from panel import Panel, fetch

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
        except (TimeoutError, ConnectionError):
            return b""

# A website can load this address. It must not pass for a switch-off, which cancels everything that waits.
answers = []
def ask():
    answers.append(p.scpi("MEAS:ALL?"))
def forge():
    fetch(p.base + "/api/sequence?cmd=OUTP%20OFF")
for _ in range(5):
    group = [threading.Thread(target=t) for t in (ask, ask, forge)]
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
    def leave(data, reset=False):
        """Sends and goes at once, without reading. With reset the connection may be gone before the board has seen it."""
        with socket.create_connection((p.ip, 5025), 5) as k:
            k.sendall(data)
            if reset:
                k.setsockopt(socket.SOL_SOCKET, socket.SO_LINGER, struct.pack("ii", 1, 0))
    for n in range(12):
        value = (other, s["vset"])[n % 2]
        leave((b"", b"*IDN?\n", b"MEAS:ALL?\n" + b"*IDN?\n" * 3)[n % 3] + f"VOLT {value}\n".encode())
        end = time.time() + 8
        while p.state()["vset"] != value:
            assert time.time() < end, f"the last command of a script that left was lost, round {n}"
    print("scripts that leave without reading: their last command is carried out")
    up = p.state()["uptime"]
    for n in range(30):
        leave(b"*IDN?\n" * (n % 3), reset=True)
    time.sleep(1)
    assert p.state()["uptime"] >= up, "a broken connection restarted the board"
    assert send(b"*IDN?\n").startswith(b"Riden,"), "their places must be free again"
    print("30 broken connections: no restart, places free again")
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
    p.set(vset=s["vset"])
    p.post("/api/port", on=int(s["port"]))
print("browser requests are dropped, scripts work: ok")
