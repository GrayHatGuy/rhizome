#!/usr/bin/env python3
"""Read-only LAN survey of a Bambu printer. Standard library only.

  python tools/bambu_lan_probe.py 192.168.1.50

Uses nmap and Wireshark (dumpcap/tshark) when installed. The access code is
prompted for, never written to report.json. It sends no print/motion commands;
the only MQTT publishes are the status queries "pushall" and "get_version".

Results go to bambu_probe_results/ (git-ignored). WARNING: capture.pcapng plus
tls_keys.log together can reveal the access code. Do not share them.
"""
import argparse, concurrent.futures as cf, ftplib, getpass, json, os, re
import shutil, socket, ssl, struct, subprocess, sys, threading, time
from pathlib import Path

NAMES = {21: "ftp", 80: "http", 322: "rtsps (X1/P2 style camera)", 443: "https",
         554: "rtsp", 990: "ftps", 1883: "mqtt", 3000: "bind/detect",
         3002: "bind/detect tls", 6000: "camera, JPEG over TLS",
         8080: "http-alt", 8883: "mqtts"}


def context(keylog=None):
    c = ssl.SSLContext(ssl.PROTOCOL_TLS_CLIENT)
    c.check_hostname = False
    c.verify_mode = ssl.CERT_NONE      # printer uses Bambu's private CA
    if keylog:
        c.keylog_filename = str(keylog)
    return c


def tls(ip, port, ctx, timeout=6):
    raw = socket.create_connection((ip, port), timeout)
    try:
        return ctx.wrap_socket(raw, server_hostname=ip)
    except Exception:
        raw.close()
        raise


def cert_names(der):
    out, i = [], 0
    while (i := der.find(b"\x55\x04\x03", i)) >= 0:
        n = der[i + 4]
        out.append(der[i + 5:i + 5 + n].decode("utf-8", "replace"))
        i += 5 + n
    return out                          # issuer CN first, then subject CN


# ---------- discovery and ports ----------
def ssdp(seconds, ip, out):
    socks = []
    for port in (1990, 2021):
        try:
            s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
            s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
            s.bind(("", port))
            try:
                s.setsockopt(socket.IPPROTO_IP, socket.IP_ADD_MEMBERSHIP,
                             socket.inet_aton("239.255.255.250") + socket.inet_aton("0.0.0.0"))
            except OSError:
                pass
            s.settimeout(0.5)
            socks.append((port, s))
        except OSError as e:
            out["errors"].append(f"udp {port}: {e}")
    end = time.time() + seconds
    while time.time() < end and socks:
        for port, s in socks:
            try:
                data, addr = s.recvfrom(4096)
            except OSError:
                continue
            if addr[0] == ip:
                text = data.decode("utf-8", "replace")
                hdr = dict(l.split(":", 1) for l in text.splitlines() if ":" in l)
                out["announcements"][str(port)] = {k.strip(): v.strip() for k, v in hdr.items()}
    for _, s in socks:
        s.close()


def is_open(ip, port, timeout=1.0):
    try:
        socket.create_connection((ip, port), timeout).close()
        return port
    except OSError:
        return None


def port_scan(ip, outdir, quick):
    found = set()
    with cf.ThreadPoolExecutor(12) as ex:
        found |= {p for p in ex.map(lambda p: is_open(ip, p, 3), NAMES) if p}
    print("  common ports open:", sorted(found) or "none")
    if quick:
        return sorted(found), "common ports only"
    nmap = tool("nmap")
    if nmap:
        print("  nmap: all TCP ports with service detection (a few minutes)...")
        base = outdir / "nmap_tcp"
        subprocess.run([nmap, "-Pn", "-p-", "-sV", "-T4", "--max-retries", "2",
                        "--script", "ssl-cert,http-title,banner", "-oN", f"{base}.txt",
                        "-oG", f"{base}.gnmap", ip], stdout=subprocess.DEVNULL)
        g = Path(f"{base}.gnmap")
        if g.exists() and "Nmap done" in g.read_text(errors="replace"):
            found |= {int(p) for p in re.findall(r"(\d+)/open/tcp", g.read_text(errors="replace"))}
            return sorted(found), "nmap, all 65535 TCP"
        print("  nmap did not finish; using built-in scan")
    print("  built-in scan of all TCP ports (about 5 minutes)...")
    with cf.ThreadPoolExecutor(200) as ex:
        found |= {p for p in ex.map(lambda p: is_open(ip, p), range(1, 65536)) if p}
    return sorted(found), "built-in connect scan, all 65535 TCP"


def fingerprint(ip, port, ctx):
    r = {"service_guess": NAMES.get(port, "unknown")}
    use_tls = False
    try:
        with tls(ip, port, ctx, 4) as s:
            use_tls = True
            cn = cert_names(s.getpeercert(True))
            r["tls"] = {"version": s.version(), "cipher": s.cipher()[0], "cert_CNs_issuer_first": cn}
    except Exception as e:
        r["tls"] = f"no ({type(e).__name__})"
    try:
        s = tls(ip, port, ctx, 4) if use_tls else socket.create_connection((ip, port), 4)
        with s:
            s.settimeout(4)
            s.sendall(f"GET / HTTP/1.1\r\nHost: {ip}\r\nConnection: close\r\n\r\n".encode())
            d = s.recv(600)
            r["http"] = d.startswith(b"HTTP/")
            r["reply_to_http_get"] = d[:300].decode("latin-1")
    except Exception as e:
        r["http"] = False
        r["reply_to_http_get"] = f"none ({type(e).__name__})"
    return r


# ---------- MQTT 3.1.1, minimal ----------
def mstr(s):
    b = s.encode()
    return struct.pack("!H", len(b)) + b


def packet(head, body):
    n, ln = len(body), b""
    while True:
        n, d = divmod(n, 128)
        ln += bytes([d | (0x80 if n else 0)])
        if not n:
            return bytes([head]) + ln + body


class Mqtt:
    def __init__(self, ip, code, ctx, cid):
        self.s, self.buf = tls(ip, 8883, ctx), b""
        self.s.sendall(packet(0x10, mstr("MQTT") + b"\x04\xc2" + struct.pack("!H", 60)
                              + mstr(cid) + mstr("bblp") + mstr(code)))
        p = self.read(8)
        if not p or p[0] >> 4 != 2:
            raise ConnectionError("no CONNACK")
        if p[1][1]:
            raise PermissionError(f"broker refused login, CONNACK code {p[1][1]} (check access code)")

    def read(self, timeout):
        end = time.time() + timeout
        while True:
            pkt = self._parse()
            if pkt:
                return pkt
            left = end - time.time()
            if left <= 0:
                return None
            self.s.settimeout(left)
            try:
                d = self.s.recv(65536)
            except (socket.timeout, ssl.SSLWantReadError):
                return None
            if not d:
                raise ConnectionError("broker closed the connection")
            self.buf += d

    def _parse(self):
        n, mult, i = 0, 1, 1
        while True:
            if len(self.buf) <= i:
                return None
            b = self.buf[i]
            n += (b & 127) * mult
            mult *= 128
            i += 1
            if not b & 128:
                break
        if len(self.buf) < i + n:
            return None
        head, body = self.buf[0], self.buf[i:i + n]
        self.buf = self.buf[i + n:]
        return head, body

    def subscribe(self, topic):
        self.s.sendall(packet(0x82, b"\x00\x01" + mstr(topic) + b"\x00"))

    def publish(self, topic, obj):
        self.s.sendall(packet(0x30, mstr(topic) + json.dumps(obj).encode()))

    def messages(self, seconds):
        end, ping = time.time() + seconds, time.time() + 30
        while (left := end - time.time()) > 0:
            if time.time() > ping:
                self.s.sendall(b"\xc0\x00")
                ping = time.time() + 30
            p = self.read(min(left, 5))
            if not p:
                continue
            head, body = p
            if head >> 4 == 9:
                yield "SUBACK", body[2:]
            elif head >> 4 == 3:
                n = struct.unpack("!H", body[:2])[0]
                skip = 2 if head & 6 else 0
                yield body[2:2 + n].decode("utf-8", "replace"), body[2 + n + skip:]

    def close(self):
        try:
            self.s.sendall(b"\xe0\x00")
        except OSError:
            pass
        self.s.close()


def merge(a, b):
    for k, v in b.items():
        if isinstance(v, dict) and isinstance(a.get(k), dict):
            merge(a[k], v)
        else:
            a[k] = v


def mqtt_survey(ip, code, serial, ctx, seconds, log):
    out = {"topics": {}, "state": {}, "wildcards": {}}
    report, request = f"device/{serial}/report", f"device/{serial}/request"
    m = Mqtt(ip, code, ctx, f"probe{os.getpid()}")
    try:
        m.subscribe(report)
        m.publish(request, {"pushing": {"sequence_id": "1", "command": "pushall"}})
        m.publish(request, {"info": {"sequence_id": "2", "command": "get_version"}})
        with open(log, "w", encoding="utf-8") as f:
            for topic, data in m.messages(seconds):
                if topic == "SUBACK":
                    out["report_suback"] = data.hex()
                    continue
                t = out["topics"].setdefault(topic, {"count": 0, "bytes": 0, "commands": {}})
                t["count"] += 1
                t["bytes"] += len(data)
                f.write(json.dumps({"t": time.time(), "topic": topic,
                                    "payload": data.decode("utf-8", "replace")}) + "\n")
                try:
                    j = json.loads(data)
                except ValueError:
                    continue
                if isinstance(j, dict):
                    merge(out["state"], j)
                    for k, v in j.items():
                        c = f"{k}.{v.get('command')}" if isinstance(v, dict) else k
                        t["commands"][c] = t["commands"].get(c, 0) + 1
    except Exception as e:
        out["error"] = f"{type(e).__name__}: {e}"
    finally:
        m.close()
    # Does the broker expose anything beyond the documented topics?
    for filt in (f"device/{serial}/#", "#", "$SYS/#"):
        r = {"suback": None, "topics": []}
        try:
            w = Mqtt(ip, code, ctx, f"probew{os.getpid()}")
            try:
                w.subscribe(filt)
                for topic, data in w.messages(8):
                    if topic == "SUBACK":
                        r["suback"] = data.hex() + (" (refused)" if data[:1] == b"\x80" else "")
                    elif topic not in r["topics"]:
                        r["topics"].append(topic)
            finally:
                w.close()
        except Exception as e:
            r["error"] = f"{type(e).__name__}: {e}"
        out["wildcards"][filt] = r
    return out


# ---------- camera and FTPS ----------
def camera(ip, code, ctx, outdir):
    def exact(s, n):
        b = b""
        while len(b) < n:
            d = s.recv(n - len(b))
            if not d:
                raise ConnectionError("closed (wrong code, or LAN liveview disabled)")
            b += d
        return b
    with tls(ip, 6000, ctx, 10) as s:
        s.sendall(struct.pack("<IIII", 0x40, 0x3000, 0, 0)
                  + b"bblp".ljust(32, b"\0") + code.encode().ljust(32, b"\0"))
        sizes, times = [], []
        for i in range(5):
            size = struct.unpack("<I", exact(s, 16)[:4])[0]
            if not 0 < size < 10_000_000:
                raise ValueError(f"implausible frame size {size}")
            img = exact(s, size)
            sizes.append(size)
            times.append(time.time())
            if i == 0:
                (outdir / "camera_frame.jpg").write_bytes(img)
        span = times[-1] - times[0]
        return {"works": True, "jpeg": img[:2] == b"\xff\xd8", "frame_bytes": sizes,
                "fps": round(4 / span, 2) if span else None}


class ImplicitFTPS(ftplib.FTP_TLS):
    _s = None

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
            conn = self.context.wrap_socket(conn, session=self.sock.session)
        return conn, size


def ftps(ip, code, ctx):
    f, out = ImplicitFTPS(context=ctx), {}
    f.connect(ip, 990, timeout=10)
    out["banner"] = f.getwelcome()
    f.login("bblp", code)
    f.prot_p()
    for d in ("/", "/cache", "/timelapse", "/logger"):
        lines = []
        try:
            f.retrlines(f"LIST {d}", lines.append)
            out[d] = lines[:60]
        except Exception as e:
            out[d] = f"{type(e).__name__}: {e}"
    f.close()
    return out


# ---------- Wireshark ----------
def tool(name):
    p = shutil.which(name)
    if p:
        return p
    for base in (os.environ.get("ProgramFiles", ""), os.environ.get("ProgramFiles(x86)", "")):
        for d in ("Wireshark", "Nmap"):
            c = Path(base) / d / f"{name}.exe"
            if base and c.exists():
                return str(c)
    return None


def start_capture(ip, path):
    dump = tool("dumpcap")
    if not dump or os.name != "nt":
        return None, "dumpcap (Wireshark) not found" if not dump else "auto-capture is Windows only"
    ps = (f"(Get-NetAdapter -InterfaceIndex (Find-NetRoute -RemoteIPAddress {ip})[0]"
          ".InterfaceIndex).InterfaceGuid")
    guid = subprocess.run(["powershell", "-NoProfile", "-Command", ps],
                          capture_output=True, text=True).stdout.strip()
    if not guid:
        return None, "could not identify the network adapter"
    p = subprocess.Popen([dump, "-q", "-i", rf"\Device\NPF_{guid}", "-f",
                          f"host {ip} or udp port 2021 or udp port 1990", "-w", str(path)],
                         stdout=subprocess.DEVNULL, stderr=subprocess.PIPE, text=True)
    time.sleep(3)
    if p.poll() is not None:
        return None, "dumpcap failed: " + p.stderr.read()[-300:]
    return p, "ok"


def analyse(pcap, keys, outdir, code):
    ts = tool("tshark")
    if not ts or not pcap.exists():
        return "tshark or capture not available"
    common = [ts, "-r", str(pcap), "-o", f"tls.keylog_file:{keys}", "-d", "tls.port==8883,mqtt"]
    jobs = {"PROTOCOLS": ["-q", "-z", "io,phs"],
            "TCP CONVERSATIONS": ["-q", "-z", "conv,tcp"],
            "UDP CONVERSATIONS": ["-q", "-z", "conv,udp"],
            "TLS HANDSHAKES": ["-Y", "tls.handshake.type in {1,2}", "-T", "fields", "-e", "ip.src",
                               "-e", "ip.dst", "-e", "tcp.dstport", "-e", "tls.handshake.type",
                               "-e", "tls.handshake.ciphersuite"],
            # Deliberately no mqtt.passwd / verbose output here.
            "MQTT PACKETS": ["-Y", "mqtt", "-T", "fields", "-e", "frame.time_relative", "-e", "ip.src",
                             "-e", "mqtt.msgtype", "-e", "mqtt.topic", "-e", "mqtt.len"]}
    text = ""
    for title, args in jobs.items():
        r = subprocess.run(common + args, capture_output=True, text=True, errors="replace")
        text += f"\n===== {title} =====\n{r.stdout[:60000]}{r.stderr[-400:]}\n"
    (outdir / "wireshark_summary.txt").write_text(text.replace(code, "<code>") if code else text,
                                                  encoding="utf-8")
    return "ok"


def main():
    a = argparse.ArgumentParser()
    a.add_argument("ip")
    a.add_argument("--quick", action="store_true", help="common ports only")
    a.add_argument("--seconds", type=int, default=60, help="MQTT listening time")
    a.add_argument("--serial", help="only if it cannot be read from the certificate")
    a = a.parse_args()
    try:
        socket.inet_aton(a.ip)
    except OSError:
        sys.exit("give an IPv4 address")
    out = Path(__file__).resolve().parent.parent / "bambu_probe_results"
    out.mkdir(exist_ok=True)
    (out / ".gitignore").write_text("*\n")
    for old in ("tls_keys.log", "capture.pcapng"):
        (out / old).unlink(missing_ok=True)
    keys, pcap = out / "tls_keys.log", out / "capture.pcapng"
    code = getpass.getpass("Printer access code (hidden; Enter to skip login tests): ").strip()
    rep = {"ip": a.ip, "started": time.strftime("%Y-%m-%d %H:%M:%S")}

    def save():
        t = json.dumps(rep, indent=1, ensure_ascii=False)
        (out / "report.json").write_text(t.replace(code, "<code>") if code else t, encoding="utf-8")

    def step(name, fn):
        print(f"[{name}]")
        try:
            rep[name] = fn()
        except Exception as e:
            rep[name] = {"error": f"{type(e).__name__}: {e}"}
            print("  ", rep[name]["error"])
        save()

    disc = {"announcements": {}, "errors": []}
    th = threading.Thread(target=ssdp, args=(40, a.ip, disc), daemon=True)
    th.start()
    print("[ports]")
    ports, how = port_scan(a.ip, out, a.quick)
    rep["scan_method"], rep["open_ports"] = how, ports
    save()

    ctx = context(keys)
    cap, rep["capture"] = start_capture(a.ip, pcap)
    print("[capture]", rep["capture"])
    try:
        step("fingerprints", lambda: {str(p): fingerprint(a.ip, p, ctx) for p in ports})
        fp = rep["fingerprints"]
        cns = (fp.get("8883", {}).get("tls") or {}) if isinstance(fp, dict) else {}
        cns = cns.get("cert_CNs_issuer_first", []) if isinstance(cns, dict) else []
        serial = a.serial or (cns[-1] if cns else None)
        rep["serial"] = serial
        if code:
            if serial:
                step("mqtt", lambda: mqtt_survey(a.ip, code, serial, ctx, a.seconds,
                                                 out / "mqtt_messages.jsonl"))
            if 6000 in ports:
                step("camera", lambda: camera(a.ip, code, ctx, out))
            if 990 in ports:
                step("ftps", lambda: ftps(a.ip, code, ctx))
        th.join(45)
        rep["discovery"] = disc
    finally:
        if cap:
            time.sleep(1)
            cap.terminate()
            cap.wait()
    step("wireshark", lambda: analyse(pcap, keys, out, code))
    rep["finished"] = time.strftime("%Y-%m-%d %H:%M:%S")
    save()
    print(f"\nDone. Open ports: {ports}\nResults: {out}")


if __name__ == "__main__":
    main()
