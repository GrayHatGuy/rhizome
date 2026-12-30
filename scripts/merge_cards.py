#!/usr/bin/env python3
"""Merges the print logs of two Rhizome hubs that watched the same printer.

  python scripts/merge_cards.py KEEP ADD OUT

KEEP  copy of the "rhizome" folder of the hub whose reels and reel words stay (its log is complete in the result)
ADD   copy of the other hub's "rhizome" folder. Only prints that KEEP doesn't have are taken from it
OUT   new folder for the result. It must not exist yet. KEEP and ADD are only read

Two rows are the same print if their times overlap by half or more: one printer can't do two prints at once.
Needs Python 3.8 or later, nothing else."""
import csv, json, os, shutil, sys
from datetime import datetime

MARK = b"\xef\xbb\xbf"

def fail(t):
    sys.exit("Stopped, nothing written: " + t)

def folder(p):
    """The folder that holds jobs.csv: p itself or p/rhizome."""
    for q in (p, os.path.join(p, "rhizome")):
        if os.path.isfile(os.path.join(q, "jobs.csv")): return q
    fail(f"no jobs.csv in {p}")

def when(s):
    try: return datetime.strptime(s, "%Y-%m-%d %H:%M:%S").timestamp()
    except ValueError: return None

class Row:
    def __init__(self, raw, head, number):
        self.raw, self.number = raw.rstrip(b"\r\n") + b"\r\n", number
        c = next(csv.reader([raw.decode("utf-8", "replace").rstrip("\r\n")]))
        self.c = dict(zip(head, c))
        self.end = when(self.c.get("end", ""))
        self.start = when(self.c.get("start", ""))
        try: self.seconds = float(self.c.get("duration_s") or 0)
        except ValueError: self.seconds = 0
        if self.end is not None and self.start is None: self.start = self.end - self.seconds
        self.name = self.c.get("name", "")
    def text(self):
        g = self.c
        return (f'{g.get("end") or "no date":19}  {g.get("result",""):9} {(g.get("filament_used_g") or g.get("filament_g") or "?"):>6} g  '
                f'{g.get("filament_type") or "not recorded"} {g.get("filament_color","")}  {self.name[:50]}')

def read(path):
    with open(os.path.join(path, "jobs.csv"), "rb") as f: data = f.read()
    if data.startswith(MARK): data = data[3:]
    lines = [l for l in data.split(b"\n") if l.strip(b"\r")]
    if not lines or not lines[0].startswith(b"end,start,"): fail(f"{path}/jobs.csv has no column titles")
    head = lines[0].decode().strip().split(",")
    return head, [Row(l, head, i + 1) for i, l in enumerate(lines[1:])]

def same(a, b):
    if a.end is None or b.end is None:
        return a.end is b.end and a.name == b.name and abs(a.seconds - b.seconds) <= max(60, 0.05 * a.seconds)
    both = min(a.end, b.end) - max(a.start, b.start)
    short = min(a.end - a.start, b.end - b.start)
    return both >= 0.5 * short if short > 120 else both >= -60

def main():
    if len(sys.argv) != 4: sys.exit(__doc__)
    keep, add, out = folder(sys.argv[1]), folder(sys.argv[2]), sys.argv[3]
    if os.path.abspath(keep) == os.path.abspath(add): fail("KEEP and ADD are the same folder")
    if os.path.exists(out): fail(f"{out} exists already")
    head, base = read(keep)
    head2, other = read(add)
    if head != head2: fail("the two logs have different columns. Start both hubs on the same version once, then copy again")
    try:
        with open(os.path.join(keep, "filament.json"), encoding="utf-8") as f: raw = f.read(); fil = json.loads(raw)
    except (OSError, ValueError) as e: fail(f"can't read filament.json of the hub to keep: {e}")
    if fil.get("v") != 2: fail("filament.json has an unknown version")
    if fil.get("rows", 0) > len(base): fail("filament.json of the hub to keep counts more prints than its log has")

    twins, new, odd = [], [], []
    for o in other:
        m = [b for b in base if same(b, o)]
        (twins if m else new).append((o, m[0]) if m else o)
        if m and m[0].name[:60] != o.name[:60]: odd.append((o, m[0]))
    # Clocks an hour apart would make every shared print look new.
    shift = {}
    for o in new:
        for b in base:
            if o.end and b.end and o.name and o.name == b.name and abs(o.seconds - b.seconds) < 60:
                d = o.end - b.end; q = round(d / 900)
                if q and abs(q) <= 56 and abs(d - q * 900) < 90: shift[q] = shift.get(q, 0) + 1
    clocks = [q * 15 for q, n in shift.items() if n >= 2]

    # In order of time. The rows of KEEP never change places among themselves: the counters rely on their order.
    merged, wait = [], sorted((o for o in new if o.end is not None), key=lambda r: r.end)
    for b in base:
        while wait and b.end is not None and wait[0].end < b.end: merged.append(wait.pop(0))
        merged.append(b)
    merged += wait + [o for o in new if o.end is None]
    place = {id(r): i + 1 for i, r in enumerate(merged)}
    pos = [0] + [place[id(b)] for b in base]                # old row number -> new one
    n, total = len(base), len(merged)
    old_rows = fil.get("rows", 0)

    def after(k):                                           # "counts from the row after k"
        return pos[k + 1] - 1 if k < n else total
    fil["rows"] = total
    if fil.get("all", 0): fil["all"] = after(fil["all"])
    for r in fil.get("resets", []): r[2] = after(r[2])
    for k in fil.get("kept", []):
        for i in range(6, len(k) - 1, 2): k[i], k[i + 1] = after(k[i]), pos[min(k[i + 1], n)]

    # Added between the last print before a reel change and the first one after it: which reel it was isn't known.
    marks = {r[2] for r in json.loads(raw).get("resets", [])} - {0}
    unsure = [o for o in new if o.end is not None and any(pos[k] < place[id(o)] <= after(k) for k in marks if k <= n)]

    os.makedirs(os.path.join(out, "prints"))
    with open(os.path.join(out, "jobs.csv"), "wb") as f:
        f.write((",".join(head) + "\r\n").encode()); f.writelines(r.raw for r in merged)
    with open(os.path.join(out, "filament.json"), "w", encoding="utf-8", newline="") as f: json.dump(fil, f, separators=(",", ":"))
    p = os.path.join(keep, "prints")
    if os.path.isdir(p):
        for x in os.listdir(p):
            if x.endswith(".csv"): shutil.copy2(os.path.join(p, x), os.path.join(out, "prints", x))
    curves = 0
    for o in new:
        s = os.path.basename(o.c.get("samples", ""))
        a, b = os.path.join(add, "prints", s), os.path.join(out, "prints", s)
        if s and os.path.isfile(a) and not os.path.exists(b): shutil.copy2(a, b); curves += 1
    for src, name in ((keep, "events.csv"), (add, "events_other_hub.csv")):
        e = os.path.join(src, "events.csv")
        if os.path.isfile(e): shutil.copy2(e, os.path.join(out, name))

    t = ["Rhizome card merge", f"Kept: {n} prints, reels and words from {keep}", f"Other log: {len(other)} prints in {add}",
         f"  {len(twins)} are the same print as one in the kept log: left out",
         f"  {len(new)} are new: added, {curves} with their temperature curve", f"Result: {total} prints", "", "Added:"]
    t += ["  " + o.text() for o in new] or ["  none"]
    if odd:
        t += ["", "Same time, other name. Taken as one print, the kept log's row stays. Check these:"]
        for o, b in odd: t += ["  kept   " + b.text(), "  other  " + o.text()]
    diff = [(o, b) for o, b in twins if any(o.c.get(k) != b.c.get(k) for k in ("result", "filament_type", "filament_color", "filament_g"))]
    if diff:
        t += ["", "The same print, but logged differently. The kept log's row stays:"]
        for o, b in diff: t += ["  kept   " + b.text(), "  other  " + o.text()]
    if unsure:
        t += ["", "Added around a reel change, so not counted for the reel that came after it. Correct the weight by hand if one was:"]
        t += ["  " + o.text() for o in unsure]
    nodate = [o for o in new if o.end is None]
    if nodate: t += ["", f"{len(nodate)} added prints have no date and are at the end."]
    if clocks: t += ["", f"WARNING: several prints differ by exactly {clocks} minutes. The hubs' clocks may be set to different time zones, and prints may be in twice."]
    if any(os.path.isfile(os.path.join(x, "current.json")) for x in (keep, add)):
        t += ["", "NOTE: a print was still running on one of the cards when it was copied. It isn't in the result."]
    if old_rows != n: t += ["", f"NOTE: the kept hub had counted {old_rows} of its {n} rows. It adds up the rest by itself."]
    t = "\n".join(t) + "\n"
    with open(os.path.join(out, "merge-report.txt"), "w", encoding="utf-8") as f: f.write(t)
    print(t)

if __name__ == "__main__":
    main()
