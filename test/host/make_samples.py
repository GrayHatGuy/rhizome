"""Writes sliced-file look-alikes: sizes in the headers, sizes left out, and plate 2 of 3."""
import io, random, struct, sys, zipfile, zlib
from pathlib import Path
def png(n, fill):
    c = lambda t, d: struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d))
    return b"\x89PNG\r\n\x1a\n" + c(b"IHDR", b"\0" * 13) + c(b"IDAT", bytes([fill]) * (n - 57)) + c(b"IEND", b"")
class Stream(io.RawIOBase):                    # not seekable, so zipfile leaves the sizes out
    def __init__(s): s.b = bytearray()
    def writable(s): return True
    def write(s, d): s.b += d; return len(d)
random.seed(1)
head = ("; HEADER_BLOCK_START\n; BambuStudio 02.09.02.65\n; model printing time: 1h 5m 10s; total estimated time: 1h 11m 9s\n"
        "; total layer number: 272\n; total filament length [mm] : 12389.20\n; total filament weight [g] : 37.55\n; HEADER_BLOCK_END\n")
body = head + "".join(f"G1 X{random.random():.5f} Y{random.random():.5f}\n" for _ in range(60000))
def build(out, plate, others, body=body, size=8184):
    with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED) as z:
        z.writestr("[Content_Types].xml", "<x/>" * 90)
        for p in others: z.writestr(zipfile.ZipInfo(f"Metadata/plate_{p}.png"), png(size, 0x22 if p == plate else 0x33))
        z.writestr(zipfile.ZipInfo("Metadata/plate_no_light_1.png"), png(2644, 0x44))
        for p in others: z.writestr(zipfile.ZipInfo(f"Metadata/top_{p}.png"), png(6550, 0x33 if p == plate else 0x55))
        z.writestr("Metadata/project_settings.config", "".join(str(random.random()) for _ in range(1200)))
        z.writestr(f"Metadata/plate_{plate}.gcode.md5", "a" * 32)
        z.writestr(f"Metadata/plate_{plate}.gcode", body)
        z.writestr("Metadata/slice_info.config", "<config/>")
d = Path(sys.argv[1]); d.mkdir(parents=True, exist_ok=True)
build(d / "sizes.gcode.3mf", 1, [1]); s = Stream(); build(s, 1, [1]); (d / "nosizes.gcode.3mf").write_bytes(s.b); build(d / "plate2.gcode.3mf", 2, [1, 2, 3])
# Plate 7 of 7 with large pictures: they alone are 300 KB, and the G-code comes after them
build(d / "many.gcode.3mf", 7, range(1, 8), size=36000)
# The same print, sliced again: for the print log
build(d / "again.dat", 1, [1], body.replace("37.55", "120.00").replace("total estimated time: 1h 11m 9s", "total estimated time: 4h 0m 0s"))
