#!/usr/bin/env python3
"""Packs the browser installer: the page in site/, the firmware, and the licenses of the parts by others.

    python scripts/make_site.py            build the firmware and write .pio/site
    python scripts/make_site.py --serve    the same, then open it on this PC at http://localhost:8000
    --no-build                             use the firmware that is already in .pio/build

The firmware is always built without Bambu Lab's error descriptions, and this script stops if any are
in it. On GitHub, .github/workflows/installer.yml runs it.
"""
import argparse, base64, hashlib, html, http.server, io, json, os, re, shutil, subprocess, sys, tarfile, urllib.request

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, ".pio", "site")
REPO = "https://github.com/GrayHatGuy/rhizome"
BOARDS = {"xiao_s3": "Rhizome for the XIAO ESP32S3", "s3_8mb": "Rhizome for ESP32-S3 with 8 MB PSRAM",
          "tdisplay_s3": "Rhizome for the T-Display-S3"}
# ESP Web Tools, checked against this sum. It is served from the page itself, not from another site.
TOOL = "https://registry.npmjs.org/esp-web-tools/-/esp-web-tools-10.5.2.tgz"
TOOL_SHA512 = "i5qsHv1bnrb/9gmKEN7qIaDTMOMy6OctrgFVXStrU2s79erY2Z7IKydveNk0eDhQTarfwyR4eXspOUIF6kYawg=="


def stop(why):
    sys.exit("make_site: " + why)


def read(*p):
    with open(os.path.join(ROOT, *p), "rb") as f:
        return f.read()


def packages():
    core = os.environ.get("PLATFORMIO_CORE_DIR") or os.path.join(os.path.expanduser("~"), ".platformio")
    return os.path.join(core, "packages", "framework-arduinoespressif32")


def check(name, fw, version):
    """The exact file that people will get."""
    if b"RHIZOME-FW:%s;BOARD:%s;" % (version.encode(), name.encode()) not in fw:
        stop("%s is not version %s for this board. Build again" % (name, version))
    at = fw.find(b"BRE1" + bytes(8))
    if at < 0:
        stop("%s contains Bambu Lab's error descriptions" % name)
    # The builder's home folder, as Windows, macOS and Linux write it.
    if re.search(rb"[A-Za-z]:[/\\]+Users[/\\]|/Users/[^/\0]+/|/home/(?!runner/)[^/\0]+/|/sessions/", fw):
        stop("%s contains a folder of the PC it was built on" % name)


def tool(out):
    cache = os.path.join(ROOT, ".pio", os.path.basename(TOOL))
    if not os.path.isfile(cache):
        with urllib.request.urlopen(TOOL, timeout=60) as r, open(cache, "wb") as f:
            shutil.copyfileobj(r, f)
    with open(cache, "rb") as f:
        data = f.read()
    if base64.b64encode(hashlib.sha512(data).digest()).decode() != TOOL_SHA512:
        os.remove(cache)
        stop("the download of ESP Web Tools is damaged. Try again")
    os.makedirs(os.path.join(out, "esp-web-tools"))
    with tarfile.open(fileobj=io.BytesIO(data)) as t:
        for m in t.getmembers():
            name = m.name.replace("package/dist/web/", "")
            if m.isfile() and (m.name == "package/dist/web/" + os.path.basename(m.name) or m.name == "package/LICENSE"):
                with open(os.path.join(out, "esp-web-tools", os.path.basename(name)), "wb") as f:
                    f.write(t.extractfile(m).read())


def licenses(out, source):
    """Notices for what is inside the firmware and the page."""
    d = os.path.join(out, "licenses")
    os.makedirs(d)
    lib = os.path.join(ROOT, ".pio", "libdeps", "hub_xiao_s3")
    parts = [("Rhizome", "LICENSE.md", os.path.join(ROOT, "LICENSE.md")),
             ("Rhizome, notice", "NOTICE.txt", os.path.join(ROOT, "NOTICE")),
             ("Parts by others", "THIRD-PARTY.md", os.path.join(ROOT, "THIRD-PARTY.md")),
             ("Arduino core for the ESP32, LGPL-2.1", "arduino-esp32.txt", os.path.join(ROOT, "licenses", "LGPL-2.1.txt")),
             ("Apache-2.0: ESP-IDF, camera driver and example, ESP Web Tools", "Apache-2.0.txt", os.path.join(ROOT, "licenses", "Apache-2.0.txt")),
             ("ESP-IDF and the parts in it: lwIP, FreeRTOS, wpa_supplicant, TLSF, newlib and others", "ESP-IDF.txt", os.path.join(ROOT, "licenses", "ESP-IDF.txt")),
             ("The words that name a reel: python-mnemonic, MIT", "mnemonic-MIT.txt", os.path.join(ROOT, "licenses", "mnemonic-MIT.txt")),
             ("Lit and pako, inside ESP Web Tools", "web-parts.txt", os.path.join(ROOT, "licenses", "web-parts.txt")),
             ("ArduinoJson, MIT", "ArduinoJson.txt", os.path.join(lib, "ArduinoJson", "LICENSE.txt")),
             ("PubSubClient, MIT", "PubSubClient.txt", os.path.join(lib, "PubSubClient", "LICENSE.txt"))]
    rows = ""
    for title, name, path in parts:
        if not os.path.isfile(path):
            stop("missing license text: " + path)
        name = name.replace(".md", ".txt")                    # so that the browser shows it
        shutil.copyfile(path, os.path.join(d, name))
        rows += '<li><a href="%s">%s</a></li>' % (name, html.escape(title))
    with open(os.path.join(d, "index.html"), "w", encoding="utf-8", newline="\n") as f:
        f.write('<!DOCTYPE html><html lang="en"><meta charset="utf-8"><meta name="viewport" content="width=device-width">'
                "<title>Rhizome: licenses</title><style>body{color-scheme:dark;background:#000;color:#cfdad3;font:15px/1.8 monospace;"
                "margin:24px}a{color:#5fd787}</style><h1>Licenses</h1><ul>%s</ul><p>The complete source of these files is at "
                '<a href="%s">%s</a>. <a href="../">Back to the installer</a></p></html>\n' % (rows, source, source))


def main():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument("--serve", action="store_true")
    a.add_argument("--no-build", action="store_true")
    a = a.parse_args()
    version = re.search(r'BR_VERSION "(.+)"', read("include", "version.h").decode()).group(1)
    if not a.no_build:
        env = dict(os.environ, RHIZOME_ERROR_LIST="none")
        cmd = ["pio", "run"] + [x for b in BOARDS for x in ("-e", "hub_" + b)]
        if subprocess.call(cmd, cwd=ROOT, env=env, shell=os.name == "nt"):
            stop("the build failed")
    sha = os.environ.get("GITHUB_SHA", "")
    source = REPO + ("/tree/" + sha if sha else "")
    if os.path.isdir(OUT):
        shutil.rmtree(OUT)
    os.makedirs(OUT)
    for b, title in BOARDS.items():
        d = os.path.join(ROOT, ".pio", "build", "hub_" + b)
        os.makedirs(os.path.join(OUT, b))
        parts = []
        for path, offset in ((os.path.join(d, "bootloader.bin"), 0x0), (os.path.join(d, "partitions.bin"), 0x8000),
                             (os.path.join(packages(), "tools", "partitions", "boot_app0.bin"), 0xE000),
                             (os.path.join(d, "firmware.bin"), 0x10000)):
            if not os.path.isfile(path):
                stop("missing: " + path)
            shutil.copyfile(path, os.path.join(OUT, b, os.path.basename(path)))
            parts.append({"path": b + "/" + os.path.basename(path), "offset": offset})
        with open(os.path.join(OUT, b, "firmware.bin"), "rb") as f:
            check(b, f.read(), version)
        with open(os.path.join(OUT, "manifest-%s.json" % b), "w", newline="\n") as f:
            json.dump({"name": title, "version": version, "new_install_prompt_erase": True, "new_install_improv_wait_time": 0,
                       "builds": [{"chipFamily": "ESP32-S3", "parts": parts}]}, f, indent=1)
    page = read("site", "index.html").decode("utf-8").replace("@VERSION@", version)
    # A file needs /blob/, the project's front page doesn't.
    page = page.replace("@SOURCE@/", REPO + "/blob/" + (sha or "main") + "/").replace("@SOURCE@", source)
    with open(os.path.join(OUT, "index.html"), "w", encoding="utf-8", newline="\n") as f:
        f.write(page)
    for x in ("logo.svg", "icon.svg"):
        shutil.copyfile(os.path.join(ROOT, "web", x), os.path.join(OUT, x))
    tool(OUT)
    licenses(OUT, source)
    print("make_site: version %s is in %s" % (version, os.path.relpath(OUT, ROOT)))
    if a.serve:
        serve()


def serve():
    class H(http.server.SimpleHTTPRequestHandler):
        # Windows can have another type for .js in its registry, and browsers then refuse the script.
        extensions_map = {"": "application/octet-stream", ".html": "text/html; charset=utf-8", ".js": "text/javascript",
                          ".json": "application/json", ".svg": "image/svg+xml", ".txt": "text/plain; charset=utf-8"}

        def __init__(self, *x, **k):
            super().__init__(*x, directory=OUT, **k)
    print("Open http://localhost:8000 in Chrome, Edge or Firefox. Ctrl+C stops it.")
    try:
        http.server.ThreadingHTTPServer(("127.0.0.1", 8000), H).serve_forever()
    except KeyboardInterrupt:
        pass


if __name__ == "__main__":
    main()
