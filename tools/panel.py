"""Talks to a panel over HTTP, for the check scripts."""
import json, socket, struct, time, urllib.error, urllib.parse, urllib.request

SETTINGS = {"vset": "VOLT", "iset": "CURR", "ovp": "VOLT:PROT", "ocp": "CURR:PROT", "buzz": "SYST:BEEP:STAT",
            "boot": "OUTP:PON", "light": "DISP:BRIG"}
RULES = ["TIME", "CHAR", "CURR"]

def fetch(request, timeout=8):
    """Waits for its turn while the board is busy (429, nothing was done)."""
    for left in range(20, -1, -1):
        try:
            return urllib.request.urlopen(request, timeout=timeout).read()
        except urllib.error.HTTPError as e:
            if e.code != 429 or not left:
                raise
        time.sleep(0.2)

class Panel:
    def __init__(self, ip):
        self.ip = socket.gethostbyname(ip)  # once: a Mac takes 5 s to find riden.local, and every request would wait for it
        self.base = f"http://{self.ip}"
        self.scpi("SYST:REM")  # or the first state would be an old one

    def get(self, path):
        r = urllib.request.Request(self.base + path, headers={"X-Panel": "1"})  # counts as an open page, which keeps the board connected
        return json.loads(fetch(r))

    def state(self):
        return self.get("/api/state")

    def post(self, path, headers=None, **form):
        r = urllib.request.Request(self.base + path, urllib.parse.urlencode(form).encode(), {"X-Panel": "1"} if headers is None else headers)
        try:
            return 200, fetch(r).decode()
        except urllib.error.HTTPError as e:
            return e.code, e.read().decode()

    def scpi(self, cmd, **more):  # (status, answer or errors); 400 = refused, nothing done; 502 = the supply didn't do it
        return self.post("/scpi", cmd=cmd, **more)

    def do(self, cmd):
        code, text = self.scpi(cmd)
        assert code == 200, (cmd, code, text)
        return text.strip()

    def set(self, **values):
        self.do(";".join(f":{SETTINGS[k]} {v}" for k, v in values.items()))
        return self.state()

    def rule(self, k, on, value):
        self.do(f":OUTP:AUTO:{RULES[k]} {value};{RULES[k]}:STAT {int(on)}")

    def steps(self, steps):
        """Takes what /api/sequence gives."""
        self.do(":SEQ:CLE" + "".join(";ADD " + ",".join(str(x) for x in (q if q[0] != "OFF" else (q[0], q[3]))) for q in steps))

SECTORS, SECTOR, HEAD, INDEX = 250, 4096, 32, 64  # INDEX: bytes per sector in the index; of the log in flash, see firmware/src/log.h

def raw(p, path):
    try:
        return 200, fetch(p.base + path, 30)
    except urllib.error.HTTPError as e:
        return e.code, e.read()

def crc16(data):
    c = 0xFFFF
    for b in data:
        c ^= b
        for _ in range(8):
            c = c >> 1 ^ (0xA001 if c & 1 else 0)
    return c

def heads(p):
    """Sector number and head of every sector in use, by log."""
    logs, data = {}, raw(p, "/api/log/index")[1]
    assert len(data) == SECTORS * INDEX
    for n in range(SECTORS):
        h = data[n * INDEX:][:HEAD]
        magic, sum_, seq, start, rows, every, nth = struct.unpack("<5I2H", h[:24])
        if magic == 0x32474C52 and sum_ == crc16(h[8:]):
            logs.setdefault(seq - nth, []).append((nth, n, rows, every, start))
    return logs

def rows_of(p, log):
    """The slots of a log: rows and events."""
    rows, events = [], []
    for _, n, before, _, _ in sorted(heads(p)[log]):
        assert before == len(rows), "rows are missing"
        data = raw(p, f"/api/log/data?sector={n}&count=1")[1]
        assert len(data) == SECTOR
        for at in range(HEAD, SECTOR, 16):
            slot = data[at:at + 16]
            if slot[0] == 0xFF:
                break
            assert slot[1] == crc16(slot[:1] + b"\0" + slot[2:]) & 0xFF, "damaged"
            (events if slot[0] & 0x80 else rows).append(slot)
    return rows, events
