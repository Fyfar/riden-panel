"""Check a live panel: python3 tools/check_board.py <ip>. Never turns the output on; restores the setpoints."""
import gzip, json, sys, time, urllib.error, urllib.parse, urllib.request

base = f"http://{sys.argv[1]}"

def state():
    return json.load(urllib.request.urlopen(base + "/api/state", timeout=8))

def post(headers={"X-Panel": "1"}, path="set", **form):
    r = urllib.request.Request(base + "/api/" + path, urllib.parse.urlencode(form).encode(), headers)
    try:
        return 200, json.load(urllib.request.urlopen(r, timeout=8))
    except urllib.error.HTTPError as e:
        return e.code, e.read().decode()

s = state()
assert s["online"] and s["on"] == 0, "module must be online with its output off"
for bad in ("-1", "abc", "", "nan", "99", "5x"):
    assert post(vset=bad)[0] == 400, bad
assert post(iset="6.5")[0] == 400 and post(on="2")[0] == 400 and post(boot="1")[0] == 400 and post()[0] == 400
assert post({}, vset="3.3")[0] == 403, "request without X-Panel must be refused"
assert post(vset="3.3", iset="9")[0] == 400 and state()["vset"] == s["vset"], "one bad value must block the whole change"
assert post({"X-Panel": "1", "Host": "evil.example"}, vset="3.3")[0] == 403, "foreign Host must be refused"
page = urllib.request.urlopen(base + "/", timeout=8)
assert gzip.decompress(page.read()).rstrip().endswith(b"</html>")
try:
    urllib.request.urlopen(urllib.request.Request(base + "/", headers={"If-None-Match": page.headers["ETag"]}), timeout=8)
    raise AssertionError("unchanged page must answer 304")
except urllib.error.HTTPError as e:
    assert e.code == 304
tests = {"vset": 3.29, "iset": 0.057, "ovp": 15.5, "ocp": 1.234}
try:
    for k, v in tests.items():
        code, r = post(**{k: v})
        assert code == 200, (k, r)
        print(f"{k}={v}: immediate readback {r[k]}")
        time.sleep(1.5)
        assert state()[k] == v, (k, state()[k])
    assert post(**{k: s[k] for k in tests})[0] == 200, "all four at once"
    presets = json.load(urllib.request.urlopen(base + "/api/presets", timeout=8))
    print("presets", presets)
    assert len(presets) == 9
    old = dict(zip(tests, presets[8]))
    if old["vset"] <= s["vmax"] and old["iset"] <= 6.1:  # only touch M9 if it can be put back
        try:
            code, now = post(path="presets", slot=9)
            assert code == 200 and now[8] == [s[k] for k in tests] and now[:8] == presets[:8], now
        finally:
            assert post(**old)[0] == 200 and post(path="presets", slot=9)[1] == presets, "M9 not restored"
        print("M9 saved and restored")
    assert post(path="presets", slot=10)[0] == 400
    for k, v in (("light", s["light"] - 1 if s["light"] else 1), ("buzz", 1 - s["buzz"])):
        assert post(**{k: v})[1][k] == v, k
        assert post(**{k: s[k]})[1][k] == s[k], k
finally:
    print("restore", post(**{k: s[k] for k in tests})[0])
time.sleep(1.5)
e = state()
assert all(e[k] == s[k] for k in tests)
assert post(on=0)[0] == 200 and state()["on"] == 0
ok = sum(state()["online"] for _ in range(50))
assert ok == 50, ok
a = len(urllib.request.urlopen(base + "/api/history", timeout=8).read())
time.sleep(5)
b = len(urllib.request.urlopen(base + "/api/history", timeout=8).read())
assert a % 4 == 0 and (b == 7200 or 16 <= b - a <= 28), (a, b)
print("all checks passed")
