"""Load test for a real board: python3 tools/check_load.py <ip>. Five browsers' worth of requests for 30 s; changes nothing."""
import gzip, json, sys, threading, time, urllib.request

base, stop = f"http://{sys.argv[1]}", time.time() + 30
times, errors, heaps = [], [], []

def get(path):
    t = time.time()
    try:
        r = urllib.request.Request(base + path, headers={"Connection": "close", "X-Panel": "1"})
        body = urllib.request.urlopen(r, timeout=8).read()
        times.append(time.time() - t)
        return body
    except OSError as e:
        errors.append(f"{path} {e}")

def browser():
    n = 0
    while time.time() < stop:
        if n % 20 == 0:
            for path in ("/", "/api/history", "/api/presets", "/api/sequence", "/api/log/index", "/api/log/data?sector=0&count=8"):
                body = get(path)
                if path == "/" and body and not gzip.decompress(body).rstrip().endswith(b"</html>"):
                    errors.append("page is damaged")
        body = get("/api/state")
        if body:
            heaps.append(json.loads(body)["heap"])
        n += 1
        time.sleep(0.4)

before = json.loads(get("/api/state"))
all_ = [threading.Thread(target=browser) for _ in range(5)]
[t.start() for t in all_]
[t.join() for t in all_]
time.sleep(3)
after = json.loads(get("/api/state"))
times.sort()
print(f"{len(times)} answers, {len(errors)} errors, median {times[len(times)//2]:.2f} s, worst {times[-1]:.2f} s, "
      f"free memory {before['heap']} -> lowest {min(heaps)} -> {after['heap']}")
print(*errors[:5], sep="\n")
assert after["uptime"] > before["uptime"], "the board restarted"
assert len(errors) <= len(times) // 100 and after["online"] and min(heaps) > 8000
