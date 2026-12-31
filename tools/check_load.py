"""Load test for a real board: python3 tools/check_load.py <ip>. Five clients ask without pauses for 30 s, more than the board accepts at once.
Others break off in the middle, and the output is switched off again and again. Never turns it on, changes nothing."""
import gzip, json, socket, struct, sys, threading, time, urllib.error, urllib.request
from panel import Panel

p = Panel(sys.argv[1])
before = p.state()
assert before["online"] and not before["on"] and not before["armed"], "module must be online with its output off and nothing armed"
stop = time.time() + 30
times, offs, errors, heaps, refused, cancelled = [], [], [], [], [], []

def get(path):
    t = time.time()
    try:
        r = urllib.request.Request(p.base + path, headers={"Connection": "close", "X-Panel": "1"})
        body = urllib.request.urlopen(r, timeout=8).read()
        times.append(time.time() - t)
        return body
    except urllib.error.HTTPError as e:
        text = e.read()
        if e.code == 429:
            refused.append(path)
        elif e.code == 503 and b"switched off" in text:
            cancelled.append(path)
        else:
            errors.append(f"{path} {e} {text}")
    except OSError as e:
        errors.append(f"{path} {e}")
    return None

def browser():
    while time.time() < stop:
        for path in ("/", "/api/history", "/api/presets", "/api/sequence", "/api/log/index", "/api/log/data?sector=0&count=8") + ("/api/state",) * 6:
            body = get(path)
            if body and path == "/" and not gzip.decompress(body).rstrip().endswith(b"</html>"):
                errors.append("page is damaged")
            if body and path == "/api/state":
                heaps.append(json.loads(body)["heap"])
            if not body:
                time.sleep(0.1)

def vanish():
    while time.time() < stop:
        try:
            with socket.create_connection((p.ip, 80), 5) as k:
                k.sendall(f"GET /api/log/data?sector=0&count=8 HTTP/1.1\r\nHost: {p.ip}\r\n\r\n".encode())
                time.sleep(0.05)
                k.setsockopt(socket.SOL_SOCKET, socket.SO_LINGER, struct.pack("ii", 1, 0))  # gone without a goodbye
        except OSError:
            pass
        time.sleep(1)

def off():
    while time.time() < stop:
        t = time.time()
        try:
            answer = p.scpi("OUTP OFF")
            offs.append(time.time() - t)
            if answer[0] != 200:
                errors.append(f"OUTP OFF {answer}")
        except OSError as e:
            errors.append(f"OUTP OFF {e}")
        time.sleep(1.5)

all_ = [threading.Thread(target=t) for t in [browser] * 5 + [vanish, off]]
[t.start() for t in all_]
[t.join() for t in all_]
time.sleep(3)
after = p.state()
at_rest = [get("/api/state") for _ in range(20)]
times.sort()
print(f"{len(times)} answers, {len(refused)} refused as busy, {len(cancelled)} cancelled by off, {len(errors)} errors, "
      f"median {times[len(times)//2]:.2f} s, worst {times[-1]:.2f} s")
print(f"off: {len(offs)} times, worst {max(offs):.2f} s; free memory {before['heap']} -> lowest {min(heaps)} -> {after['heap']}")
print(*errors[:5], sep="\n")
assert after["uptime"] > before["uptime"], "the board restarted"
assert refused and all(at_rest), "refuses when busy, and every place is free again afterwards"
assert len(errors) <= len(times) // 100 and not any("OUTP OFF" in e for e in errors)
assert after["online"] and not after["on"] and min(heaps) > 8000
