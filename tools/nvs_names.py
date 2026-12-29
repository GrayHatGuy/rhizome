#!/usr/bin/env python3
"""NAME
    nvs_names.py - which settings a hub's memory holds, and which were erased. Names only, never a value.

SYNOPSIS
    python tools/nvs_names.py FILE

DESCRIPTION
    For finding out why a hub lost its settings. FILE is a copy of the board's settings memory, 20 KB from address 0x9000:
        pio pkg exec -p tool-esptoolpy -- esptool.py --chip esp32s3 -p COM9 read_flash 0x9000 0x5000 nvs.bin
    Reading changes nothing on the board. The FILE itself holds the Wi-Fi password and the printer's access code in plain text:
    don't send it to anyone, and delete it afterwards. What this tool prints is safe to share.
"""
import struct
import sys

STATE = {0xFFFFFFFF: "empty", 0xFFFFFFFE: "in use", 0xFFFFFFFC: "full", 0xFFFFFFF8: "being freed", 0: "damaged"}


def pages(d):
    for at in range(0, len(d) - 4095, 4096):
        p = d[at:at + 4096]
        state, seq = struct.unpack_from("<II", p)
        blank = p == b"\xff" * 4096
        rows, i = [], 0
        while i < 126:
            bits = p[32 + i // 4] >> (i % 4 * 2) & 3        # 3 = never written, 2 = there, 0 = erased
            e = p[64 + i * 32:96 + i * 32]
            span = 1
            if bits != 3 and e != b"\xff" * 32:
                name = e[8:24].split(b"\0")[0]
                if e[0] < 32 and name and all(32 < c < 127 for c in name) and 0 < e[2] <= 126:
                    rows.append((e[0], e[24] if e[0] == 0 else None, name.decode(), bits == 2))
                    span = e[2]
            i += span
        yield at // 4096, "blank" if blank else STATE.get(state, "unknown"), seq, rows


def main():
    if len(sys.argv) != 2 or sys.argv[1] in ("-h", "--help"):
        print(__doc__)
        return 0 if len(sys.argv) == 2 else 1
    d = open(sys.argv[1], "rb").read()
    all_ = list(pages(d))
    spaces = {r[1]: r[2] for p in all_ for r in p[3] if r[0] == 0}
    for n, state, seq, rows in all_:
        print(f"page {n}: {state}" + ("" if state in ("blank", "empty") else f", number {seq}"))
        for there in (True, False):
            names = [f"{spaces.get(r[0], r[0])}/{r[2]}" for r in rows if r[0] and r[3] == there]
            if names:
                print(("  there:  " if there else "  erased: ") + ", ".join(f"{k} x{names.count(k)}" if names.count(k) > 1 else k for k in dict.fromkeys(names)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
