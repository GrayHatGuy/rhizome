#!/usr/bin/env python3
"""NAME
    bambu_move_probe.py - what a Bambu A1 mini reports while it is moved, and whether it accepts moves over the network

    EXPERIMENTAL. A development tool for Rhizome 1.7 ("Controls: move the axes"). It is not part of the hub, and the hub
    doesn't use it.

WARNING
    READ THIS BEFORE YOU USE --move OR --screen.

    - IT CAN DAMAGE YOUR PRINTER. It makes the printer home and move. If the plate isn't empty, the nozzle can crash into
      what is on it. Keep hands, hair and cables away from it.
    - Be at the printer and stay there. To stop it, use the printer's own screen or its power switch.
    - IT MAY AFFECT YOUR WARRANTY AND MAY BREAK THE MAKER'S TERMS. It uses Developer Mode and commands that Bambu Lab does not
      document or support for this use. Check them yourself first.
    - IT COMES WITHOUT ANY WARRANTY, like all of Rhizome: see LICENSE.md and DISCLAIMER.md. You use it at your own risk, on
      your own printer, on your own network. Rhizome is not affiliated with Bambu Lab.

    Without them it sends no command to the printer except the request for its status.

SYNOPSIS
    python tools/bambu_move_probe.py IP SERIAL [--listen SECONDS]
    python tools/bambu_move_probe.py IP SERIAL --move
    python tools/bambu_move_probe.py IP SERIAL --screen

DESCRIPTION
    Without --move it listens. Move the printer from its own screen meanwhile: home it, then move X, Y and Z, and load or
    unload filament if you like. Before each step, type what you do, such as "home" or "x", and press Enter: the note gets
    its time in the report. It writes down what the printer reports about that, how fast, and how long the printer is
    silent when nothing happens. The hub needs that to know when it has to wait.

    With --move it tries five fixed moves, one by one, and nothing else:
        1. home all axes                 G28
        2. raise the nozzle to 50 mm     G90, G1 Z50 F600
        3. go to the middle              G90, G1 X90 Y90 F3000
        4. 10 mm to the right            G90, G1 X100 Y90 F3000
        5. back to the middle            G90, G1 X90 Y90 F3000
    It shows each one and sends it only after you typed "go". Then it asks what you saw. It stops for good if you didn't
    see what it says, if the printer reports an error, a question or a print, or if the printer goes silent.
    It changes no limits, heats nothing and moves no filament.

    With --screen it does the first three of them. Then you move the axes from the printer's own screen, and it sends the nozzle
    back: does the printer still know where it is? The same questions, checks and warnings as with --move.

    The printer must be in LAN Only mode with Developer Mode on for --move. The access code is asked for, hidden, and not
    saved. Only Python's standard library is needed.

ARGUMENTS
    IP        the printer's address on your network, for example 192.168.1.50
    SERIAL    the printer's serial number, for example 0300AA000000000

OPTIONS
    --listen SECONDS
        How long to listen. Default 120. Ctrl+C ends it early.
    --move
        Try the five moves.
    --screen
        Try moves after someone used the printer's screen.
    -h, --help
        Show this text.

EXAMPLES
    Listen while you move the printer from its screen:
        python tools/bambu_move_probe.py 192.168.1.50 0300AA000000000
    Try the moves:
        python tools/bambu_move_probe.py 192.168.1.50 0300AA000000000 --move

EXIT STATUS
    0    done
    1    nothing was sent: no connection, wrong arguments, or the printer wasn't free
    2    it stopped at one of the moves

FILES
    bambu_probe_results/move_report.json
        What was sent, reported and seen, with the access code, address and serial number replaced. The folder is git-ignored.
"""
import argparse, getpass, json, os, re, sys, threading, time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from bambu_lan_probe import Mqtt, context, merge       # noqa: E402

# The only things this tool can send besides the status request.
MOVES = [("home all axes", "G28", "the printer homed without touching anything", 90),
         ("raise the nozzle to 50 mm", "G90\nG1 Z50 F600", "the nozzle went up and stopped about 50 mm above the plate", 20),
         ("go to the middle", "G90\nG1 X90 Y90 F3000", "the nozzle is above the middle of the plate", 15),
         ("10 mm to the right", "G90\nG1 X100 Y90 F3000", "the nozzle went about 10 mm to the right", 10),
         ("back to the middle", "G90\nG1 X90 Y90 F3000", "the nozzle is back above the middle", 10)]
# --screen: does the printer still know its place after someone used its own screen? The fifth part is done by hand first.
SCREEN = MOVES[:3] + [
    ("back to the middle", "G90\nG1 X90 Y90 F3000", "the nozzle and the plate went back to the middle", 15,
     "On the PRINTER'S SCREEN tap X twice and Y twice, all the same way"),
    ("back to 50 mm", "G90\nG1 Z50 F600", "the nozzle went back up to where it was", 20,
     "On the PRINTER'S SCREEN lower the nozzle by ONE tap of Z")]
# In mm: 5 from the end of every axis, and 10 above the plate. The same as MoveRoom in include/move_core.h.
LOW, HIGH, FLOOR = 5, 175, 10


def outside(gcode):
    """What is wrong with the targets of a move, or None."""
    for axis, value in re.findall(r"([XYZ])(-?[0-9.]+)", gcode):
        if not (FLOOR if axis == "Z" else LOW) <= float(value) <= HIGH:
            return f"{axis}{value} is outside {FLOOR if axis == 'Z' else LOW} to {HIGH} mm"
    return None


NOTICES = {(0x05000500, 0x00010031), (0x05000500, 0x00010007)}
STALE = 5


def why_not(p, age, homed=False):
    """Why the printer must not be moved now, or None. The same rules as include/move_core.h."""
    st, err = p.get("gcode_state"), int(p.get("print_error") or 0)
    if not st or age > STALE:
        return "no fresh data from the printer"
    if st not in ("IDLE", "FINISH", "FAILED"):
        return f"the printer is {st}"
    if err:
        return f"the printer reports error {err >> 16:04X}-{err & 0xFFFF:04X}"
    if any((int(h.get("attr", 0)), int(h.get("code", 0))) not in NOTICES for h in p.get("hms") or []):
        return "the printer shows a health message"
    if int(p.get("stg_cur", -1)) not in (-1, 0, 255):
        return f"the printer is busy (stage {p['stg_cur']})"
    if int(p.get("mc_print_sub_stage") or 0):
        return "the printer is moving by itself"
    if homed and int(p.get("home_flag") or 0) & 7 != 7:       # one bit for each axis
        return "not all axes are homed"
    return None


def flat(d, at=""):
    for k, v in d.items():
        if isinstance(v, dict):
            yield from flat(v, f"{at}{k}.")
        else:
            yield at + k, v


class Watch:
    """Follows the printer's reports and notes every value that changes."""
    NOISE = ("temper", "sequence_id", "wifi_signal", "fan", "msg")

    def __init__(self, m, serial):
        self.m, self.topic, self.state = m, f"device/{serial}/report", {}
        self.t0 = self.last = time.time()
        self.gap, self.count, self.events = 0.0, 0, []

    def run(self, seconds, until=None, show=True):
        for topic, body in self.m.messages(seconds):
            if topic != self.topic:
                continue
            try:
                j = json.loads(body)
            except ValueError:
                continue
            now = time.time()
            self.gap, self.last, self.count = max(self.gap, now - self.last), now, self.count + 1
            old = dict(flat(self.state))
            c = j.get("print", {}).get("command")
            if c and c != "push_status":
                self.note(now, {"command": c, **{k: j["print"].get(k) for k in ("sequence_id", "param", "result", "reason")}}, show)
            merge(self.state, j)
            new = {k: v for k, v in flat(self.state) if old.get(k) != v and not any(n in k for n in self.NOISE)}
            if old and new:
                self.note(now, new, show)
            if until and until(self.state.get("print", {})):
                return

    def note(self, now, what, show):
        self.events.append({"t": round(now - self.t0, 1), **what})
        if show:
            print(f"  {now - self.t0:6.1f} s  {json.dumps(what, ensure_ascii=False)[:200]}")

    @property
    def p(self):
        return self.state.get("print", {})

    def age(self):
        return time.time() - self.last


def try_moves(w, request, rep, ask=input, moves=MOVES):
    """Sends the moves one by one. Returns True if all of them were seen."""
    for name, gcode, *_ in moves:
        if outside(gcode):
            print(f"Nothing sent. {name}: {outside(gcode)}.")
            return False
    for i, (name, gcode, seen, seconds, *by_hand) in enumerate(moves):
        if by_hand:
            ask(f"\n   {by_hand[0]}. Then press Enter here: ")
        print(f"\n{i + 1}. {name}:  {gcode!r}")
        if ask('   Hands clear, plate empty? Type "go" to send it: ').strip().lower() != "go":
            print("   Not sent. Stopped.")
            return False
        w.m.publish(request, {"pushing": {"sequence_id": "1", "command": "pushall"}})    # what it is doing now, not before the question
        n = w.count
        w.run(STALE, until=lambda p: w.count > n)
        no = why_not(w.p, w.age() if w.count > n else 1e9, homed=i > 0)
        if no:
            print(f"   Not sent: {no}. Stopped.")
            rep["steps"].append({"move": name, "not_sent": no})
            return False
        seq = str(20000 + int(time.time()) % 100000)
        step = {"move": name, "gcode": gcode, "sequence_id": seq, "t": round(time.time() - w.t0, 1)}
        rep["steps"].append(step)
        w.m.publish(request, {"print": {"sequence_id": seq, "command": "gcode_line", "param": gcode + "\n"}})
        print(f"   Sent. Watching for {seconds} s:")
        w.run(seconds)
        no = why_not(w.p, w.age(), homed=True)
        step["after"] = no or "free"
        step["seen"] = ask(f"   Did you see this: {seen}? (y/n) ").strip().lower()
        if step["seen"] != "y" or (no and "fresh" not in no):
            print("   Stopped here." + (f" The printer: {no}." if no else ""))
            return False
    return True


def main():
    if "-h" in sys.argv[1:] or "--help" in sys.argv[1:]:
        print(__doc__)
        return 0
    a = argparse.ArgumentParser(usage="python tools/bambu_move_probe.py IP SERIAL [--listen SECONDS | --move | --screen]; --help shows the manual")
    a.add_argument("ip")
    a.add_argument("serial")
    a.add_argument("--listen", type=int, default=120)
    a.add_argument("--move", action="store_true")
    a.add_argument("--screen", action="store_true")
    a = a.parse_args()
    out = Path(__file__).resolve().parent.parent / "bambu_probe_results"
    out.mkdir(exist_ok=True)
    (out / ".gitignore").write_text("*\n")
    code = getpass.getpass("Printer access code (hidden): ").strip()
    rep = {"started": time.strftime("%Y-%m-%d %H:%M:%S"), "mode": "screen" if a.screen else "move" if a.move else "listen", "steps": []}
    try:
        m = Mqtt(a.ip, code, context(), f"moveprobe{os.getpid()}")
    except Exception as e:
        sys.exit(f"No connection to the printer: {type(e).__name__}: {e}")
    w, request, good = Watch(m, a.serial), f"device/{a.serial}/request", False
    try:
        m.subscribe(w.topic)
        m.publish(request, {"pushing": {"sequence_id": "1", "command": "pushall"}})
        w.run(8, until=lambda p: "gcode_state" in p, show=False)
        if "gcode_state" not in w.p:
            sys.exit("The printer sent no status. Is the serial number right, and LAN Only mode on?")
        w.gap = 0
        if a.move or a.screen:
            no = why_not(w.p, w.age())
            if no:
                sys.exit(f"Nothing sent: {no}.")
            print("\nWARNING: experimental. This can damage your printer, and it may affect your warranty or break Bambu Lab's terms.")
            print("No warranty of any kind. You do this at your own risk. The manual (--help) has the full warning.")
            good = try_moves(w, request, rep, moves=SCREEN if a.screen else MOVES)
        else:
            print(f"Listening for {a.listen} s. Before each step on the printer's own screen, type what you do and press Enter,")
            print("for example: home, x, y, z, load, nothing. Ctrl+C ends it.")
            p = w.p
            rep["at_start"] = {k: p.get(k) for k in ("gcode_state", "stg_cur", "mc_print_sub_stage", "print_error", "home_flag")}
            rep["reported_fields"] = sorted(p)       # only the names

            def notes():
                for line in sys.stdin:
                    if line.strip():
                        w.events.append({"t": round(time.time() - w.t0, 1), "you": line.strip()[:60]})
            threading.Thread(target=notes, daemon=True).start()
            w.run(a.listen)
            good = True
    except KeyboardInterrupt:
        good = not (a.move or a.screen)
    except (OSError, ConnectionError) as e:
        rep["lost"] = f"{type(e).__name__}: {e}"
        print(f"\nConnection lost: {rep['lost']}")
    finally:
        try:
            m.close()
        except OSError:
            pass
        rep.update(seconds=round(time.time() - w.t0), reports=w.count, longest_silence_s=round(w.gap, 1), events=w.events)
        t = json.dumps(rep, indent=1, ensure_ascii=False).replace(a.serial, "<serial>").replace(a.ip, "<ip>")
        (out / "move_report.json").write_text(t.replace(code, "<code>") if code else t, encoding="utf-8")
    print(f"\n{w.count} reports, longest silence {w.gap:.1f} s. Details: {out / 'move_report.json'}")
    print("Send that file, not this window: it has no access code in it.")
    return 0 if good else 2


if __name__ == "__main__":
    sys.exit(main())
