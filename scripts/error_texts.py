# PlatformIO pre-build script: packs the printer's error descriptions into .pio/errors.bin.
#
# The texts are Bambu Lab's, so they are not part of this project. Bambu Studio keeps the list for
# each printer you have used on your PC; this reads it from there. Without Bambu Studio the build
# still works, and the hub then describes only a few common codes.
#
# Other printers: set custom_error_list in platformio.ini to the first 3 characters of the serial
# number. Other folder: set the environment variable RHIZOME_HMS to it.
# The environment variable RHIZOME_ERROR_LIST wins over custom_error_list; scripts/make_site.py sets it to none.
import json, os, struct, sys


def folders():
    home = os.path.expanduser("~")
    for base in (os.environ.get("RHIZOME_HMS"),
                 os.path.join(os.environ.get("APPDATA", ""), "BambuStudio", "hms") if os.environ.get("APPDATA") else None,
                 os.path.join(home, "Library", "Application Support", "BambuStudio", "hms"),
                 os.path.join(home, ".config", "BambuStudio", "hms")):
        if base:
            for sub in ("cloud", "local", ""):          # cloud: downloaded by Studio, newest
                yield os.path.join(base, sub)


def pack(data):
    pool, where = bytearray(), {}

    def text(s):
        s = " ".join(s.split()).replace("\u2011", "-").replace("\uff0c", ", ").replace("\u3002", ". ").strip()
        b = s.encode("utf-8")
        if b not in where:
            where[b] = len(pool)
            pool.extend(b + b"\0")
        return where[b]

    def rows(kind, digits):
        out = {}
        for x in data.get(kind, {}).get("en", []):
            code, intro = x.get("ecode", ""), x.get("intro", "")
            if len(code) == digits and intro.strip():
                out[int(code, 16)] = intro
        return sorted(out.items())

    hms = b"".join(struct.pack("<III", c >> 32, c & 0xFFFFFFFF, text(s)) for c, s in rows("device_hms", 16))
    err = b"".join(struct.pack("<II", c, text(s)) for c, s in rows("device_error", 8))
    return b"BRE1" + struct.pack("<II", len(hms) // 12, len(err) // 8) + hms + err + bytes(pool), len(hms) // 12 + len(err) // 8


def build(model, target):
    result, note = pack({}), "no list for printer type %s in Bambu Studio's folder: only common errors are described" % model
    for folder in folders():
        path = os.path.join(folder, "hms_en_%s.json" % model)
        if not os.path.isfile(path):
            continue
        try:
            with open(path, encoding="utf-8") as f:
                doc = json.load(f)
            result = pack(doc["data"])
            note = "%d descriptions from Bambu Studio's list %s" % (result[1], doc.get("ver", ""))
            break
        except (OSError, ValueError, KeyError, AttributeError, TypeError) as e:
            note = "Bambu Studio's list could not be read (%s): only common errors are described" % type(e).__name__
    os.makedirs(os.path.dirname(target), exist_ok=True)
    old = open(target, "rb").read() if os.path.isfile(target) else None
    if old != result[0]:                                 # unchanged: no rebuild
        with open(target, "wb") as f:
            f.write(result[0])
    print("Error texts: " + note)


if __name__ == "__main__":
    build(sys.argv[1], sys.argv[2])
else:
    Import("env")                                        # noqa: F821
    build(os.environ.get("RHIZOME_ERROR_LIST") or env.GetProjectOption("custom_error_list", "030"),   # noqa: F821
          os.path.join(env.subst("$PROJECT_DIR"), ".pio", "errors.bin"))   # noqa: F821
