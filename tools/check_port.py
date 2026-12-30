"""A browser must not be able to send SCPI: python3 tools/check_port.py <ip>. Never turns the output on."""
import socket, sys, time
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
finally:
    p.post("/api/port", on=int(s["port"]))
print("browser requests are dropped, scripts work: ok")
