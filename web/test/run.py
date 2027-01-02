"""Page checks in headless Chrome against the simulated supply: python3 web/test/run.py, after npm ci in web/. CHROME overrides the browser."""
import html, os, re, shutil, subprocess, sys, tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

root = Path(__file__).parents[2]
chrome = os.environ.get("CHROME") or shutil.which("google-chrome") or shutil.which("chromium") \
    or "/Applications/Google Chrome.app/Contents/MacOS/Google Chrome"

POINTERS = {"none": 1, "touch": 2, "mouse": 4}  # as Chrome numbers them; button sizes depend on it

def run(case, tmp):
    page, size, pointer = case
    r = subprocess.run([chrome, "--headless=new", "--no-sandbox", f"--user-data-dir={tmp}/{page}-{size}-{pointer}", f"--window-size={size}",
                        f"--blink-settings=primaryPointerType={POINTERS[pointer]},availablePointerTypes={POINTERS[pointer]}",
                        "--virtual-time-budget=480000", "--dump-dom", f"file://{tmp}/{page}.html"], capture_output=True, text=True, timeout=120, check=False)
    found = re.search(r'<pre id="R">(.*?)</pre>', r.stdout, re.S)
    return html.unescape(found[1]).splitlines() if found else ["FAIL no results from the page"]

with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as tmp:
    fake = """<script>let asked='',polls=0,calls=0;const json=x=>new Response(JSON.stringify(x));
window.fetch=async(u,o={})=>{if(u=='/networks')return json(++calls<2?[]:[['Cafe',-80,0],['Home <b>',-50,1]]);
if(u=='/join'){asked=o.body.get('pass');polls=0;return new Response('ok')}
return json(++polls<2?{state:'trying'}:asked=='good'?{state:'joined',ip:'192.0.2.7'}:{state:'failed',problem:'password'})}</script>"""
    setup = (root / "web/setup.html").read_text().replace("<head>", "<head>" + fake)
    test = (Path(__file__).parent / "setup.js").read_text()
    (Path(tmp) / "setup.html").write_text(setup.replace("</body>", f"<script type=module>{test}</script></body>"))
    subprocess.run(["npm", "run", "--silent", "demo", "--", "--logLevel", "warn"], cwd=root / "web", check=True)
    test = (Path(__file__).parent / "page.js").read_text()
    s = (root / "web/dist-demo/index.html").read_text()
    # the same readings each time, or two parts of the chart have the same figures now and then
    s = s.replace("<head>", "<head><script>{let s=1;Math.random=()=>(s=s*16807%2147483647)/2147483647}</script>", 1)
    i = s.rindex("</body>")
    (Path(tmp) / "panel.html").write_text(s[:i] + "<script type=module>const STATE=" + (Path(__file__).parent / "state.json").read_text() + ";" + test + "</script>" + s[i:])
    sizes = [("panel", z, "mouse") for z in ("1440,900", "1100,800", "760,1100", "500,1500")] + [("panel", "1440,900", "none"), ("panel", "760,1100", "touch"), ("panel", "500,1500", "touch"),
        ("setup", "500,900", "touch")]
    with ThreadPoolExecutor(4) as pool:
        results = list(pool.map(lambda z: run(z, tmp), sizes))
bad = 0
for size, lines in zip(sizes, results):
    fails = [x for x in lines if not x.startswith("ok ")]
    bad += len(fails)
    print(*size, sum(x.startswith("ok ") for x in lines), "ok", *fails, sep="  ")
sys.exit(bool(bad))
