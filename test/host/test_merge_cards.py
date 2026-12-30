"""scripts/merge_cards.py with two made-up logs of the same printer. Started by run.sh."""
import json, os, re, subprocess, sys, tempfile
from datetime import datetime as D, timedelta as T

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
src = open(os.path.join(ROOT, "include", "history_core.h"), encoding="utf-8").read()
i = src.index("static const char* header()")
H = "".join(re.findall(r'"([^"]*)"', src[i:src.index("}", i)])).replace("\\r\\n", "").split(",")
ok = bad = 0

def check(what, x):
    global ok, bad
    if x: ok += 1
    else: bad += 1; print("FAILED:", what)

def row(end, mins, name, g, color, shift=0):
    e = D.fromisoformat(end) + T(seconds=shift); s = e - T(minutes=mins); r = dict.fromkeys(H, "")
    r.update(end=str(e), start=str(s), name='"' + name.replace('"', '""') + '"', result="finished", duration_s=str(mins * 60), progress="100",
             samples="prints/" + s.strftime("%Y%m%d_%H%M%S") + ".csv", filament_g=str(g), filament_type='"PLA"', filament_color="#" + color, filament_used_g="%.1f" % g)
    return ",".join(r[h] for h in H)

def card(d, rows, fil, mark=False):
    os.makedirs(d + "/prints")
    with open(d + "/jobs.csv", "w", newline="", encoding="utf-8-sig" if mark else "utf-8") as f: f.write("\r\n".join([",".join(H)] + rows) + "\r\n")
    with open(d + "/filament.json", "w") as f: json.dump(fil, f)
    for r in rows: open(d + "/" + re.search(r"prints/\S+?\.csv", r).group(), "w").close()

def merge(*a): return subprocess.run([sys.executable, os.path.join(ROOT, "scripts", "merge_cards.py"), *a], capture_output=True, text=True, encoding="utf-8", env=dict(os.environ, PYTHONIOENCODING="utf-8"))
def names(d): return re.findall(r'^[^,]*,[^,]*,"((?:[^"]|"")*)"', open(d + "/jobs.csv", encoding="utf-8").read(), re.M)

with tempfile.TemporaryDirectory() as t:
    a, b, o = t + "/a", t + "/b", t + "/o"
    C, W = "00B1B7", "FFFFFF"
    fa = dict(v=2, reel=2, seed=100, reels=[["PLA", C, 2]], links=[], on=["PLA", C], kept=[["PLA", C, 1, 1000, 1000, False, 1, 3]], rows=5, all=0, resets=[["PLA", C, 3]], stock=[["PLA", C, 1000, 1000]])
    card(a, [row("2026-12-25 10:00:00", 30, "A", 10, W), row("2026-12-25 12:00:00", 30, 'B, "x"', 20, C), row("2026-12-26 12:00:00", 60, "C", 30, C),
             row("2026-12-28 12:00:00", 60, "E", 5, C), row("2026-12-28 15:00:00", 60, "F", 7, C)], fa)
    card(b + "/rhizome", [row("2026-12-25 12:00:00", 30, 'B, "x"', 20, C, 9), row("2026-12-25 14:00:00", 30, "B2", 11, C), row("2026-12-27 12:00:00", 60, "D", 13, C),
             row("2026-12-28 12:00:00", 55, "E", 5, C, -4), row("2026-12-28 13:30:00", 20, "E2", 4, C), row("2026-12-28 15:00:00", 60, "F", 7, C, 3), row("2026-12-29 15:00:00", 60, "G", 4, C)], dict(fa, rows=7), True)
    before = {p: open(p + "/jobs.csv", "rb").read() for p in (a, b + "/rhizome")}
    r = merge(a, b, o)
    check("runs", r.returncode == 0)
    check("each print once, in order of time", names(o) == ["A", 'B, ""x""', "B2", "C", "D", "E", "E2", "F", "G"])
    f = json.load(open(o + "/filament.json"))
    check("rows", f["rows"] == 9 and f["all"] == 0)
    check("the reel in use starts before E", f["resets"] == [["PLA", C, 5]])
    check("the reel on the shelf keeps B to C", f["kept"][0][6:] == [1, 4])
    check("words stay", f["seed"] == 100 and f["reels"] == fa["reels"])
    check("curves", len(os.listdir(o + "/prints")) == 9)
    check("a print around the reel change is named", "Added around a reel change" in r.stdout and r.stdout.count("  D\n") == 2)
    check("the copies stay as they were", all(open(p + "/jobs.csv", "rb").read() == x for p, x in before.items()))
    check("never overwrites", merge(a, b, o).returncode != 0)
    check("a second time adds nothing", merge(o, b, t + "/o2").returncode == 0 and open(o + "/jobs.csv", "rb").read() == open(t + "/o2/jobs.csv", "rb").read())
    check("no log: stops", merge(t + "/none", b, t + "/o3").returncode != 0 and not os.path.exists(t + "/o3"))
print(f"{ok} passed, {bad} failed")
sys.exit(bad > 0)
