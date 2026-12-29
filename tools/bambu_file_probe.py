#!/usr/bin/env python3
"""Read-only look at the print files on a Bambu printer's card. Standard library only.

  python tools/bambu_file_probe.py 192.168.1.50
  python tools/bambu_file_probe.py 192.168.1.50 --file "Name.gcode.3mf"

Shows what one sliced file contains and whether the printer allows partial reads,
which decides if the ESP32 hub can do the same. Best run while the printer is idle.
It only lists and reads: nothing on the printer is changed. The access code is
prompted for and not saved. Results go to bambu_probe_results/ (git-ignored).
"""
import argparse, ftplib, getpass, io, json, re, socket, ssl, sys, time, zipfile
from pathlib import Path

MAX_FULL = 20 * 1024 * 1024
BLOCK = 32 * 1024


class ImplicitFTPS(ftplib.FTP_TLS):
    """TLS from the first byte, and optionally the control session reused for data."""
    _s = None
    reuse = True

    @property
    def sock(self):
        return self._s

    @sock.setter
    def sock(self, v):
        if v is not None and not isinstance(v, ssl.SSLSocket):
            v = self.context.wrap_socket(v)
        self._s = v

    def ntransfercmd(self, cmd, rest=None):
        conn, size = ftplib.FTP.ntransfercmd(self, cmd, rest)
        if self._prot_p:
            conn = self.context.wrap_socket(conn, session=self.sock.session if self.reuse else None)
        return conn, size


def connect(ip, port, code, reuse=True):
    c = ssl.SSLContext(ssl.PROTOCOL_TLS_CLIENT)
    c.check_hostname = False
    c.verify_mode = ssl.CERT_NONE              # printer uses Bambu's private CA
    f = ImplicitFTPS(context=c, timeout=20)
    f.encoding = "utf-8"
    f.reuse = reuse
    f.connect(ip, port)
    f.login("bblp", code)
    f.prot_p()
    f.voidcmd("TYPE I")
    return f


class Printer:
    """The FTPS session. An A1 mini closes it when a download is cut short, so log in again then."""

    def __init__(self, ip, port, code):
        self.args, self.f, self.logins = (ip, port, code), None, 0

    def get(self):
        if self.f is None:
            self.f = connect(*self.args)
            self.logins += 1
        return self.f

    def drop(self):
        if self.f:
            self.f.close()
        self.f = None

    def list(self, folder):
        return listing(self.get(), folder)

    def read(self, path, offset=0, length=None):
        """Reads from offset; length None = to the end. Returns (bytes, seconds, survived)."""
        f = self.get()
        got, secs, reply = read_range(f, path, offset, length)
        survived = reply is not None
        if not survived:
            self.drop()
        return got, secs, survived


def read_range(f, path, offset, length):
    """Returns (bytes, seconds, server's last reply or None if the session is gone)."""
    f.voidcmd("TYPE I")                        # a listing switches to text mode, which has no partial reads
    t0, got, ended = time.time(), bytearray(), False
    conn = f.transfercmd(f"RETR {path}", rest=offset or None)
    try:
        while length is None or len(got) < length:
            d = conn.recv(BLOCK if length is None else min(BLOCK, length - len(got)))
            if not d:
                ended = True
                break
            got += d
    finally:
        conn.close()
    secs = time.time() - t0
    try:
        f.sock.settimeout(20 if ended else 4)
        reply = f.voidresp()
        f.sock.settimeout(20)
    except ftplib.Error as e:                  # 426 after hanging up early is normal
        reply = str(e)
    except (EOFError, OSError):                # closed, or no answer
        reply = None
    if reply is not None and not ended:        # some servers answer first and close right after
        try:
            time.sleep(0.2)
            f.voidcmd("NOOP")
            f.sock.settimeout(20)
        except (ftplib.Error, EOFError, OSError):
            reply = None
    return bytes(got), secs, reply


class RemoteFile(io.RawIOBase):
    """Lets zipfile read only the parts it needs from the printer."""

    def __init__(self, p, path, size):
        self.p, self.path, self.size, self.pos = p, path, size, 0
        self.cache_at, self.cache = 0, b""
        self.bytes_read = self.requests = 0

    def readable(self): return True
    def seekable(self): return True
    def tell(self): return self.pos

    def seek(self, off, whence=0):
        self.pos = {0: 0, 1: self.pos, 2: self.size}[whence] + off
        return self.pos

    def read(self, n=-1):
        if n is None or n < 0:
            n = self.size - self.pos
        n = max(0, min(n, self.size - self.pos))
        if not n:
            return b""
        if not (self.cache_at <= self.pos and self.pos + n <= self.cache_at + len(self.cache)):
            want = min(max(n, BLOCK), self.size - self.pos)
            to_end = self.pos + want >= self.size
            self.cache, _, _ = self.p.read(self.path, self.pos, None if to_end else want)
            self.cache_at = self.pos
            self.bytes_read += len(self.cache)
            self.requests += 1
        a = self.pos - self.cache_at
        d = self.cache[a:a + n]
        self.pos += len(d)
        return d

    def readinto(self, b):
        d = self.read(len(b))
        b[:len(d)] = d
        return len(d)


def listing(f, folder):
    out = []
    lines = []
    f.retrlines(f"LIST {folder}", lines.append)
    for l in lines:
        m = re.match(r"^([-d])\S*\s+\S+\s+\S+\s+\S+\s+(\d+)\s+(\S+\s+\S+\s+\S+)\s+(.+)$", l)
        if m and m[1] == "-":
            out.append({"name": m[4], "size": int(m[2]), "date": m[3]})
    return out


def look_inside(raw, out, rep):
    z = zipfile.ZipFile(raw)
    rep["contents"] = [{"name": i.filename, "size": i.file_size, "stored": i.compress_size,
                        "packed": i.compress_type != 0} for i in z.infolist()]
    names = z.namelist()
    for n in names:
        if n.lower().endswith("slice_info.config"):
            text = z.read(n).decode("utf-8", "replace")
            (out / "slice_info.xml").write_text(text, encoding="utf-8")
            rep["slice_info"] = {
                "values": dict(re.findall(r'<metadata\s+key="([^"]+)"\s+value="([^"]*)"', text)),
                "filaments": [dict(re.findall(r'(\w+)="([^"]*)"', x)) for x in re.findall(r"<filament\s([^>]*)>", text)]}
    pics = [n for n in names if re.search(r"plate_\d+\.png$", n)] or [n for n in names if n.endswith(".png")]
    if pics:
        (out / "preview.png").write_bytes(z.read(pics[0]))
        rep["preview"] = pics[0]
    codes = [n for n in names if n.endswith(".gcode")]
    if codes:
        with z.open(codes[0]) as g:
            head = g.read(6000).decode("utf-8", "replace")
        rep["gcode"] = {"name": codes[0], "header": [l for l in head.splitlines() if l.startswith(";")][:40]}


def main():
    a = argparse.ArgumentParser()
    a.add_argument("ip")
    a.add_argument("--file", help="a file in the printer's main folder; default: the smallest sliced file")
    a.add_argument("--port", type=int, default=990, help=argparse.SUPPRESS)
    a = a.parse_args()
    out = Path(__file__).resolve().parent.parent / "bambu_probe_results"
    out.mkdir(exist_ok=True)
    (out / ".gitignore").write_text("*\n")
    code = getpass.getpass("Printer access code (hidden): ").strip()
    rep = {"started": time.strftime("%Y-%m-%d %H:%M:%S")}

    def save():
        t = json.dumps(rep, indent=1, ensure_ascii=False)
        (out / "files_report.json").write_text(t.replace(code, "<code>") if code else t, encoding="utf-8")

    def step(name, fn):
        print(f"[{name}]", end=" ", flush=True)
        try:
            try:
                r = fn()
            except (EOFError, OSError):        # session lost: one more try with a new one
                p.drop()
                r = fn()
            print("ok" if r is None else r)
        except Exception as e:
            p.drop()
            rep.setdefault("errors", {})[name] = f"{type(e).__name__}: {e}"
            print("FAILED:", rep["errors"][name])
        save()

    p = Printer(a.ip, a.port, code)
    t0 = time.time()
    try:
        p.get()
    except ftplib.error_perm as e:
        sys.exit(f"The printer refused the login: {e}. Check the access code.")
    except OSError as e:
        sys.exit(f"Could not connect: {e}")
    rep["login_seconds"] = round(time.time() - t0, 2)
    p.get().voidcmd("NOOP")
    print(f"Logged in after {rep['login_seconds']} s")

    def features():
        try:
            rep["features"] = [l.strip() for l in p.get().sendcmd("FEAT").splitlines()[1:-1]]
        except ftplib.Error as e:
            rep["features"] = str(e)

    step("server features", features)

    def files():
        rep["files"] = [x for x in p.list("/") if x["name"].lower().endswith(".3mf")]
        return f"{len(rep['files'])} print files"

    step("file list", files)
    names = {x["name"]: x for x in rep.get("files", [])}
    if a.file and a.file not in names:
        sys.exit(f"No file named {a.file!r} in the printer's main folder.")
    sliced = [x for x in names.values() if x["name"].endswith(".gcode.3mf")] or list(names.values())
    pick = names[a.file] if a.file else min(sliced, key=lambda x: x["size"], default=None)
    if not pick:
        sys.exit("No print files found.")
    path, size = "/" + pick["name"], pick["size"]
    rep["file"] = pick
    print(f"Looking at {pick['name']} ({size / 1024:.0f} KB)")

    def partial():                             # from an offset to the end: no early hang-up
        n = min(BLOCK, size)
        tail, secs, _ = p.read(path, size - n)
        good = len(tail) == n and b"PK\x05\x06" in tail
        rep["partial_reads"] = {"works": good, "tail_seconds": round(secs, 2)}
        return "yes" if good else "no"

    step("read from the middle to the end", partial)

    def early():
        head, secs, survived = p.read(path, 0, 4096)
        rep["early_stop"] = {"data_ok": head[:2] == b"PK", "session_survives": survived}
        return "session survives" if survived else "printer closes the session"

    if size > 65536:
        step("stopping a download early", early)

    def contents():
        t0, before = time.time(), p.logins
        if rep.get("partial_reads", {}).get("works") and rep.get("early_stop", {}).get("data_ok"):
            r = RemoteFile(p, path, size)
            look_inside(io.BufferedReader(r, 1024), out, rep)
            rep["read"] = {"bytes": r.bytes_read, "requests": r.requests, "extra_logins": p.logins - before,
                           "seconds": round(time.time() - t0, 2)}
            return (f"read {r.bytes_read / 1024:.0f} KB of {size / 1024:.0f} KB in {r.requests} requests, "
                    f"{rep['read']['seconds']} s")
        if size > MAX_FULL:
            raise ValueError("file is over 20 MB; choose a smaller one with --file")
        d, secs, _ = p.read(path)
        rep["read"] = {"bytes": len(d), "requests": 1, "seconds": round(secs, 2)}
        look_inside(io.BytesIO(d), out, rep)
        return f"whole file, {len(d) / 1024 / max(secs, .01):.0f} KB/s"

    step("contents", contents)

    def cache():
        c = [x for x in p.list("/cache") if 0 < x["size"] <= 4096]
        if not c:
            return "nothing small to look at"
        d, _, _ = p.read("/cache/" + c[-1]["name"])
        rep["cache_file"] = {"name": c[-1]["name"], "text": d.decode("utf-8", "replace") if d.isascii() else None,
                             "hex": d[:64].hex()}
        return "text" if d.isascii() else "not plain text"

    step("small cache file", cache)

    def log():
        c = [x for x in p.list("/logger") if x["size"] > 0]
        if not c:
            return "none"
        d, _, _ = p.read("/logger/" + c[-1]["name"], 0, 4096)
        share = sum(32 <= b < 127 or b in (9, 10, 13) for b in d) / max(len(d), 1)
        rep["log_file"] = {"readable_share": round(share, 2), "hex": d[:32].hex()}
        return "looks like text" if share > 0.9 else "not plain text (probably encrypted or packed)"

    step("printer log", log)

    def no_reuse():                            # the ESP32's TLS library makes session reuse difficult
        g = connect(a.ip, a.port, code, reuse=False)
        try:
            n = min(BLOCK, size) if rep.get("partial_reads", {}).get("works") else size
            d, _, _ = read_range(g, path, size - n, None)
            rep["works_without_session_reuse"] = b"PK\x05\x06" in d
        except Exception as e:
            rep["works_without_session_reuse"] = False
            rep["without_session_reuse"] = f"{type(e).__name__}: {e}"
        finally:
            g.close()
        return "yes" if rep["works_without_session_reuse"] else "no"

    step("works without TLS session reuse", no_reuse)
    p.drop()

    s = rep.get("slice_info", {})
    print("\n--- Summary ---")
    print("Partial reads:", rep.get("partial_reads", {}).get("works", "failed"),
          "| session survives an early stop:", rep.get("early_stop", {}).get("session_survives", "not tested"),
          "| without session reuse:", rep.get("works_without_session_reuse", "failed"))
    for k in ("prediction", "weight"):
        if k in s.get("values", {}):
            print(f"{k}: {s['values'][k]}")
    for x in s.get("filaments", []):
        print("filament:", ", ".join(f"{k}={v}" for k, v in x.items() if k in ("type", "color", "used_g", "used_m")))
    print("Preview picture:", rep.get("preview", "none"))
    print("Results:", out)


if __name__ == "__main__":
    main()
