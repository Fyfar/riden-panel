"""Page checks in headless Chrome against the simulated supply: python3 web/test/run.py, after npm ci in web/. CHROME overrides the browser."""
import html, os, re, shutil, subprocess, sys, tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

root = Path(__file__).parents[2]
chrome = os.environ.get("CHROME") or shutil.which("google-chrome") or shutil.which("chromium") \
    or "/Applications/Google Chrome.app/Contents/MacOS/Google Chrome"

POINTERS = {"none": 1, "touch": 2, "mouse": 4}  # as Chrome numbers them; button sizes depend on it

def run(case, page, tmp):
    size, pointer = case
    r = subprocess.run([chrome, "--headless=new", "--no-sandbox", f"--user-data-dir={tmp}/{size}-{pointer}", f"--window-size={size}",
                        f"--blink-settings=primaryPointerType={POINTERS[pointer]},availablePointerTypes={POINTERS[pointer]}",
                        "--virtual-time-budget=90000", "--dump-dom", f"file://{page}"], capture_output=True, text=True, timeout=120)
    found = re.search(r'<pre id="R">(.*?)</pre>', r.stdout, re.S)
    return html.unescape(found[1]).splitlines() if found else ["FAIL no results from the page"]

with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as tmp:
    page = Path(tmp) / "demo.html"
    subprocess.run(["npm", "run", "--silent", "demo", "--", "--logLevel", "warn"], cwd=root / "web", check=True)
    test = (Path(__file__).parent / "page.js").read_text()
    s = (root / "web/dist-demo/index.html").read_text()
    i = s.rindex("</body>")
    page.write_text(s[:i] + "<script type=module>" + test + "</script>" + s[i:])
    sizes = [(z, "mouse") for z in ("1440,900", "1100,800", "760,1100", "500,1500")] + [("1440,900", "none"), ("760,1100", "touch"), ("500,1500", "touch")]
    with ThreadPoolExecutor(4) as pool:
        results = list(pool.map(lambda z: run(z, page, tmp), sizes))
bad = 0
for size, lines in zip(sizes, results):
    fails = [x for x in lines if not x.startswith("ok ")]
    bad += len(fails)
    print(*size, sum(x.startswith("ok ") for x in lines), "ok", *fails, sep="  ")
sys.exit(bool(bad))
