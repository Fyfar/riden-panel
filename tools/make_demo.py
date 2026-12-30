"""Builds a demo page from the real web/index.html plus a fake supply: python3 tools/make_demo.py out.html"""
import base64, re, sys
from pathlib import Path

root = Path(__file__).parent.parent
s = (root / "web/index.html").read_text()

def swap(a, b):
    global s
    assert s.count(a) == 1, (s.count(a), a)
    s = s.replace(a, b)

s = re.sub(r"url\((fonts/[\w-]+\.woff2)\)", lambda m: "url(data:font/woff2;base64," + base64.b64encode((root / "web" / m[1]).read_bytes()).decode() + ")", s)
swap("<title>RK6006</title>", """<title>RK6006 panel demo</title>
<meta name="claude:search" content="Demo of a web control panel for the RK6006 bench power supply, running on simulated values. The left panel sets voltage, current, cutoffs and presets, switches the output and shows an operating point map; the right side shows large live readings above a trend chart. Also: lab power supply dashboard, PSU remote control.">""")
swap("matchMedia('(prefers-color-scheme:light)').matches?", "(document.documentElement.dataset.theme?document.documentElement.dataset.theme=='light':matchMedia('(prefers-color-scheme:light)').matches)?")
swap('<span class="sp row" style="gap:8px"><button id="kpoff"', """<label class="row sp" style="font-size:15px"><span class="dim">Demo with simulated values. Load</span> <select id="load"><option value="vary">Changing at random</option><option value="res">10 Ω resistor</option><option value="short">Almost a short</option><option value="open">Nothing</option></select></label>
<span class="row" style="gap:8px"><button id="kpoff\"""")
i = s.rindex("<script>")
s = s[:i] + "<script>\n" + (root / "web/fake/supply.js").read_text() + "</script>\n" + s[i:]
Path(sys.argv[1]).write_text(s)
