"""Talks to a panel over HTTP, for the check scripts."""
import json, urllib.error, urllib.parse, urllib.request

SETTINGS = {"vset": "VOLT", "iset": "CURR", "ovp": "VOLT:PROT", "ocp": "CURR:PROT", "buzz": "SYST:BEEP:STAT",
            "boot": "OUTP:PON", "light": "DISP:BRIG"}
RULES = ["TIME", "CHAR", "CURR"]

class Panel:
    def __init__(self, ip):
        self.ip, self.base = ip, f"http://{ip}"

    def get(self, path):
        return json.load(urllib.request.urlopen(self.base + path, timeout=8))

    def state(self):
        return self.get("/api/state")

    def post(self, path, headers=None, **form):
        r = urllib.request.Request(self.base + path, urllib.parse.urlencode(form).encode(), {"X-Panel": "1"} if headers is None else headers)
        try:
            return 200, urllib.request.urlopen(r, timeout=8).read().decode()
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
        self.do(":SEQ:LIST " + ",".join(str(x) for q in steps for x in q))
