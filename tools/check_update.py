"""Installs a firmware file as the panel does, after trying a damaged and an interrupted one:
python3 tools/check_update.py <ip> .pio/build/esp8266/firmware.bin. Never turns the output on. Restarts the board."""
import http.client, sys, time
from pathlib import Path
from panel import Panel

p, image = Panel(sys.argv[1]), Path(sys.argv[2]).read_bytes()
s = p.state()  # 0.5.0 and older don't name the chip
assert image[0] == 0xE9 and f"riden-panel:{s.get('chip', 'esp8266')}:".encode() in image, "not a firmware file for this board"
assert not s["on"], "the output must be off"

TABLE = []
for n in range(256):
    c = n << 24
    for _ in range(8):
        c = ((c << 1) ^ (0x04C11DB7 if c & 0x80000000 else 0)) & 0xFFFFFFFF
    TABLE.append(c)
crc = 0xFFFFFFFF
for x in image:
    crc = ((crc << 8) & 0xFFFFFFFF) ^ TABLE[(crc >> 24) ^ x]

def start(sum=crc):
    code, text = p.post("/api/update/start", size=len(image), crc=sum)
    assert code == 200, text

def send(data):
    k = http.client.HTTPConnection(p.ip, timeout=60)
    k.request("POST", "/api/update", data, {"X-Panel": "1", "Content-Type": "application/octet-stream"})
    r = k.getresponse()
    return r.status, r.read().decode()

assert p.post("/api/update/start", {}, size=len(image), crc=crc)[0] == 403, "another website must not start an update"
assert send(image[:5000])[0] == 409, "no file without a start"
assert p.post("/api/update/start", size=9_000_000, crc=crc)[0] == 400, "too large"

start(crc ^ 1)
code, text = p.scpi("VOLT 1")
assert code == 400 and "update" in text, "settings must wait for the update"
t = time.time()
code, text = send(image)
assert code == 400 and "damaged" in text, (code, text)
print(f"damaged file refused after {time.time() - t:.1f} s: ok")

start()
k = http.client.HTTPConnection(p.ip, timeout=20)
k.putrequest("POST", "/api/update")
for h, v in (("X-Panel", "1"), ("Content-Type", "application/octet-stream"), ("Content-Length", str(len(image)))):
    k.putheader(h, v)
k.endheaders()
k.send(image[:100_000])
time.sleep(2)
k.close()
assert p.scpi("VOLT 1")[0] == 400, "still waiting for the rest"
time.sleep(16)
e = p.state()
assert e["uptime"] > s["uptime"] and e["online"] and p.scpi(f"CURR {s['iset']}")[0] == 200, "must work on as before"
print("interrupted file dropped, the panel works on: ok")

start()
t = time.time()
code, text = send(image)
assert code == 200, (code, text)
print(f"file sent in {time.time() - t:.1f} s")
time.sleep(4)
while True:
    assert time.time() - t < 90, "the board did not come back"
    try:
        e = p.state()
        if e["uptime"] < 60 and e["online"]:
            break
    except OSError:
        pass
    time.sleep(1)
assert not e["on"] and all(e[k] == s[k] for k in ("vset", "iset", "ovp", "ocp", "port", "auto")), "settings must survive"
print(f"installed {e['ver']}, back after {time.time() - t:.0f} s, output off, settings kept: ok")
