#!/usr/bin/env python3
"""NAME
    bambu_start_probe.py - try how a Bambu A1 mini starts a print from its card over the network

    EXPERIMENTAL. A development tool for Rhizome 2.0 ("print again"). It is not part of the hub, the hub
    doesn't use it, and it has not been tried on many printers.

WARNING
    READ THIS BEFORE YOU USE IT.

    - IT CAN DAMAGE YOUR PRINTER. It makes the printer move, heat up and print with nobody at its screen. If
      the plate isn't empty, the nozzle or the bed can crash into what is on it. A wrong file, the wrong
      filament or a file for another printer can clog or damage the nozzle, the bed or the plate.
    - IT CAN START A FIRE HAZARD LIKE ANY UNATTENDED PRINT. Never start a print with it unless you are at the
      printer and stay there.
    - IT MAY AFFECT YOUR WARRANTY AND MAY BREAK THE MAKER'S TERMS. It uses Developer Mode and commands that
      Bambu Lab does not document or support for this use. Damage caused this way may not be covered. Check
      your warranty and Bambu Lab's terms yourself before you use it.
    - IT WRITES TO THE PRINTER'S CARD with --upload and --edit. A file with changed G-code is not what the
      slicer made, and the printer may do with it what no slicer would allow.
    - IT COMES WITHOUT ANY WARRANTY, like all of Rhizome: see LICENSE.md and DISCLAIMER.md. You use it at
      your own risk, on your own printer, on your own network. Rhizome is not affiliated with Bambu Lab.

    If any of this is not acceptable to you, do not run it with --file or --upload. Listing the card, with
    neither of them, starts nothing and changes nothing.

SYNOPSIS
    python tools/bambu_start_probe.py IP SERIAL
    python tools/bambu_start_probe.py IP SERIAL --file NAME [--plate N] [--form {1,2,3}] [--watch SECONDS]
    python tools/bambu_start_probe.py IP SERIAL --upload PATH [--edit {stale,fixed}] [--plate N] [--form {1,2,3}]

DESCRIPTION
    Without --file or --upload it lists the sliced files in the main folder of the printer's card and starts
    nothing. With one of them it starts a print, after showing what it is about to do and after you typed
    "start". Then it watches the printer and says whether the print started.

    THIS STARTS A REAL PRINT. Be at the printer, with an empty plate and the right filament loaded. The
    printer homes and levels the bed: anything left on the plate can crash the Z axis. To stop the print, use
    the printer's own screen.

    The printer must be in LAN Only mode with Developer Mode on, idle and without an error; otherwise nothing
    is sent. One start command is sent per run, so a print is never started twice. The access code is asked
    for, hidden, and not saved. Only Python's standard library is needed.

ARGUMENTS
    IP        the printer's address on your network, for example 192.168.1.50
    SERIAL    the printer's serial number, for example 0300AA000000000

OPTIONS
    --file NAME
        Start this file, which is already in the card's main folder. Nothing on the card is changed.
    --upload PATH
        Copy a sliced .gcode.3mf file from this PC to the card as rhizome_test.gcode.3mf, check its size
        there, then start it. The file stays on the card.
    --edit stale | fixed
        With --upload: add one comment line to the end of the plate's G-code first. "stale" leaves the
        checksum inside the file as it was, "fixed" makes it new. Shows whether the printer refuses changed
        G-code. The file goes to the card as rhizome_stale.gcode.3mf or rhizome_fixed.gcode.3mf.
    --plate N
        The plate to print. Default: the only plate of an uploaded file, else 1.
    --form 1 | 2 | 3
        How the file is named to the printer, which differs between firmware versions:
        1 = ftp:///NAME (default), 2 = file:///sdcard/NAME, 3 = file:///mnt/sdcard/NAME.
        If nothing starts, the tool names the form to try next.
    --watch SECONDS
        How long to watch the printer after the command. Default 90. Ctrl+C ends the watching, not the print.
    -h, --help
        Show this text.

EXAMPLES
    List the card:
        python tools/bambu_start_probe.py 192.168.1.50 0300AA000000000
    Start a file that is on the card:
        python tools/bambu_start_probe.py 192.168.1.50 0300AA000000000 --file "Cube.gcode.3mf"
    The same with the second way of naming it:
        python tools/bambu_start_probe.py 192.168.1.50 0300AA000000000 --file "Cube.gcode.3mf" --form 2
    Copy a file from the PC and start it:
        python tools/bambu_start_probe.py 192.168.1.50 0300AA000000000 --upload Cube.gcode.3mf
    Does the printer check the checksum?
        python tools/bambu_start_probe.py 192.168.1.50 0300AA000000000 --upload Cube.gcode.3mf --edit stale

EXIT STATUS
    0    the card was listed, or the print started, or you didn't type "start"
    1    nothing was sent: no connection, wrong arguments, the printer is busy or has an error, or the copy failed
    2    the command was sent, but the print did not start in the time watched

FILES
    bambu_probe_results/start_report.json
        What was sent and what the printer answered, with the access code, address and serial number
        replaced. The folder is git-ignored.

NOTES
    The start command (project_file) is what other open projects send for a file on the card; all cloud ids
    in it are 0. Bed leveling is on, and AMS, timelapse and the other calibrations are off. The printer uses
    whatever filament is loaded; the tool doesn't check it against the file.

    A hub that is connected to the same printer keeps running. It will show the print like any other.
"""
import argparse, getpass, hashlib, io, json, os, re, sys, time, zipfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from bambu_file_probe import connect, listing          # noqa: E402
from bambu_lan_probe import Mqtt, context, merge       # noqa: E402

FORMS = {1: "ftp:///{}", 2: "file:///sdcard/{}", 3: "file:///mnt/sdcard/{}"}
IDLE = ("IDLE", "FINISH", "FAILED")
TEST_NAME = "rhizome_test.gcode.3mf"


def plates(data):
    """Plate numbers that have G-code in a sliced file."""
    with zipfile.ZipFile(io.BytesIO(data)) as z:
        return sorted(int(m[1]) for n in z.namelist() if (m := re.fullmatch(r"Metadata/plate_(\d+)\.gcode", n)))


def edited(data, plate, fix):
    """The same file with one comment line at the end of the plate's G-code. fix: its checksum is made new too."""
    code, sum_ = f"Metadata/plate_{plate}.gcode", f"Metadata/plate_{plate}.gcode.md5"
    out = io.BytesIO()
    with zipfile.ZipFile(io.BytesIO(data)) as z, zipfile.ZipFile(out, "w") as w:
        if code not in z.namelist():
            sys.exit(f"The file has no {code}.")
        new = z.read(code).rstrip(b"\n") + b"\n; rhizome test line\n"
        old_sum = z.read(sum_).decode().strip() if sum_ in z.namelist() else ""
        for i in z.infolist():
            d = z.read(i.filename)
            if i.filename == code:
                d = new
            elif i.filename == sum_ and fix:
                h = hashlib.md5(new).hexdigest()
                d = (h.upper() if old_sum.isupper() else h).encode()
            w.writestr(i, d, compress_type=i.compress_type)
    return out.getvalue(), bool(old_sum)


def command(name, plate, form, seq):
    """What other open projects send for a file on the card. Nothing here is cloud data: all ids are 0."""
    return {"print": {"sequence_id": str(seq), "command": "project_file", "param": f"Metadata/plate_{plate}.gcode",
                      "project_id": "0", "profile_id": "0", "task_id": "0", "subtask_id": "0",
                      "subtask_name": re.sub(r"(\.gcode)?\.3mf$", "", name), "file": "", "url": FORMS[form].format(name),
                      "md5": "", "timelapse": False, "bed_type": "auto", "bed_leveling": True, "flow_cali": False,
                      "vibration_cali": False, "layer_inspect": False, "ams_mapping": "", "use_ams": False}}


def upload(f, name, data):
    f.voidcmd("TYPE I")
    conn = f.transfercmd(f"STOR /{name}")
    try:
        for at in range(0, len(data), 32768):
            conn.sendall(data[at:at + 32768])
    finally:
        conn.close()                           # no TLS goodbye: some printers never answer it
    return f.voidresp()


def main():
    if "-h" in sys.argv[1:] or "--help" in sys.argv[1:]:
        print(__doc__)
        return
    a = argparse.ArgumentParser(usage="python tools/bambu_start_probe.py IP SERIAL [--file NAME | --upload PATH] [options]; --help shows the manual")
    a.add_argument("ip")
    a.add_argument("serial")
    a.add_argument("--file", help="a sliced file in the card's main folder")
    a.add_argument("--upload", help="a sliced file on this PC, copied to the card first")
    a.add_argument("--edit", choices=("stale", "fixed"), help="with --upload: change the G-code by one comment line")
    a.add_argument("--plate", type=int, help="default: the file's only plate, else 1")
    a.add_argument("--form", type=int, choices=sorted(FORMS), default=1,
                   help="how the file is named to the printer: " + ", ".join(f"{k} = {v.format('NAME')}" for k, v in FORMS.items()))
    a.add_argument("--watch", type=int, default=90, help="seconds to watch the printer afterwards")
    a = a.parse_args()
    if a.file and a.upload:
        sys.exit("Give --file or --upload, not both.")
    if a.edit and not a.upload:
        sys.exit("--edit needs --upload: the file is changed on this PC, not on the printer.")
    out = Path(__file__).resolve().parent.parent / "bambu_probe_results"
    out.mkdir(exist_ok=True)
    (out / ".gitignore").write_text("*\n")
    code = getpass.getpass("Printer access code (hidden): ").strip()
    rep = {"started": time.strftime("%Y-%m-%d %H:%M:%S"), "form": FORMS[a.form]}

    def save():
        t = json.dumps(rep, indent=1, ensure_ascii=False).replace(a.serial, "<serial>").replace(a.ip, "<ip>")
        (out / "start_report.json").write_text(t.replace(code, "<code>") if code else t, encoding="utf-8")

    # 1. The card.
    try:
        f = connect(a.ip, 990, code)
    except Exception as e:
        sys.exit(f"No connection to the printer's file server: {type(e).__name__}: {e}")
    files = [x for x in listing(f, "/") if x["name"].lower().endswith(".3mf")]
    rep["files"] = files
    save()
    print(f"{len(files)} print files in the card's main folder:")
    for x in sorted(files, key=lambda x: x["name"].lower()):
        print(f"  {x['size'] / 1024:8.0f} KB  {x['date']}  {x['name']}")
    if not a.file and not a.upload:
        print("\nNothing started. Add --file \"NAME\" to start one of these.")
        return

    plate = a.plate
    if a.upload:
        data = Path(a.upload).read_bytes()
        try:
            have = plates(data)
        except zipfile.BadZipFile:
            sys.exit("That isn't a sliced .gcode.3mf file.")
        if not have:
            sys.exit("That file has no G-code. In the slicer: slice, then File > Export > Export plate sliced file.")
        plate = plate or have[0]
        name = TEST_NAME
        if a.edit:
            data, had_sum = edited(data, plate, a.edit == "fixed")
            name = f"rhizome_{a.edit}.gcode.3mf"
            rep["edit"] = {"kind": a.edit, "file_had_checksum": had_sum}
            if not had_sum:
                print("Note: this file has no checksum inside, so 'stale' and 'fixed' are the same test.")
    else:
        name = a.file
        if name not in {x["name"] for x in files}:
            sys.exit(f"No file named {name!r} in the card's main folder.")
        plate = plate or 1
    rep.update(name=name, plate=plate)

    # 2. The printer must be idle, and say so itself.
    m = Mqtt(a.ip, code, context(), f"startprobe{os.getpid()}")
    report, request = f"device/{a.serial}/report", f"device/{a.serial}/request"
    m.subscribe(report)
    m.publish(request, {"pushing": {"sequence_id": "1", "command": "pushall"}})
    state = {}
    for topic, body in m.messages(8):
        if topic == report:
            try:
                merge(state, json.loads(body))
            except ValueError:
                pass
            if "gcode_state" in state.get("print", {}):
                break
    p = state.get("print", {})
    rep["before"] = {k: p.get(k) for k in ("gcode_state", "print_error", "subtask_name", "gcode_file", "stg_cur")}
    save()
    if "gcode_state" not in p:
        m.close()
        sys.exit("The printer sent no status. Is the serial number right, and LAN Only mode on?")
    if p["gcode_state"] not in IDLE or p.get("print_error"):
        m.close()
        sys.exit(f"Not started: the printer is {p['gcode_state']}" + (f", error {p['print_error']}" if p.get("print_error") else "") + ".")

    # 3. Ask, with everything named.
    print(f"\nFile:   {name}" + (f"  (from {a.upload}" + (f", G-code changed, checksum {a.edit})" if a.edit else ")") if a.upload else ""))
    print(f"Plate:  {plate}\nNamed:  {FORMS[a.form].format(name)}")
    print("Bed leveling on, no AMS, no timelapse. The printer uses the filament that is loaded now.")
    print("The plate must be EMPTY. Be at the printer; stop it on its own screen.")
    print("\nWARNING: experimental. This can damage your printer, and it may affect your warranty or break Bambu Lab's")
    print("terms: it uses Developer Mode and commands that are not supported for this. No warranty of any kind.")
    print("You do this at your own risk. The manual (--help) has the full warning.")
    if input('Type "start" to start this print: ').strip().lower() != "start":
        m.close()
        print("Nothing started." + (" Nothing was copied to the card." if a.upload else ""))
        return
    if a.upload:
        print("Copying to the card...", end=" ", flush=True)
        try:
            f = connect(a.ip, 990, code)       # the first session may have run out while the question was open
            rep["upload_reply"] = upload(f, name, data)
        except Exception as e:
            rep["upload_error"] = f"{type(e).__name__}: {e}"
            save()
            m.close()
            sys.exit(f"failed: {rep['upload_error']}. Nothing started.")
        time.sleep(5)                          # others found the printer needs a moment before it sees the file
        try:
            f = connect(a.ip, 990, code)
            on_card = {x["name"]: x["size"] for x in listing(f, "/")}.get(name)
        except Exception:
            on_card = None
        rep["upload_size"] = [len(data), on_card]
        save()
        if on_card != len(data):
            m.close()
            sys.exit(f"the card has {on_card} of {len(data)} bytes. Nothing started.")
        print("done")

    # 4. One command, then watch.
    cmd = command(name, plate, a.form, int(time.time()) % 100000 + 20000)
    rep["command"] = cmd
    m.publish(request, cmd)
    print(f"Sent. Watching for {a.watch} s (Ctrl+C ends the watching, not the print):")
    seen, last, t0 = [], None, time.time()
    rep["seen"] = seen
    try:
        for topic, body in m.messages(a.watch):
            if topic != report:
                continue
            try:
                j = json.loads(body)
            except ValueError:
                continue
            q = j.get("print", {})
            if q.get("command") == "project_file":
                rep["reply"] = q
                print(f"  {time.time() - t0:5.1f} s  printer's reply: result {q.get('result')!r}, reason {q.get('reason')!r}")
            merge(state, j)
            s = state.get("print", {})
            now = {k: s.get(k) for k in ("gcode_state", "stg_cur", "print_error", "subtask_name", "gcode_file", "gcode_file_prepare_percent")}
            hms = [h for h in s.get("hms") or []]
            if hms:
                now["hms"] = hms
            if now != last:
                last = now
                seen.append({"t": round(time.time() - t0, 1), **now})
                print(f"  {time.time() - t0:5.1f} s  {now}")
                save()
    except KeyboardInterrupt:
        pass
    m.close()
    final = (last or {}).get("gcode_state")
    started = final in ("PREPARE", "RUNNING", "PAUSE", "SLICING")
    rep["verdict"] = "started" if started else "not started"
    save()
    if started:
        print(f"\nSTARTED with form {a.form}. Stop it on the printer's screen if you don't want this print.")
    else:
        nxt = a.form % len(FORMS) + 1
        print(f"\nNot started (the printer is {final}). Look at its screen for a message, then try --form {nxt}.")
    if a.upload:
        print(f"{name} stays on the printer's card.")
    print(f"Details: {out / 'start_report.json'}. Send that file, not this window: it has no access code in it.")
    sys.exit(0 if started else 2)


if __name__ == "__main__":
    main()
