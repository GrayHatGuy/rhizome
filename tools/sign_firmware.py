#!/usr/bin/env python3
"""NAME
    sign_firmware.py - the keys for Rhizome's updates over Wi-Fi, and the signature on a firmware file

SYNOPSIS
    python tools/sign_firmware.py keys --spare FOLDER [--key FILE] [--header FILE]
    python tools/sign_firmware.py sign FIRMWARE.bin [--key FILE] [--header FILE]
    python tools/sign_firmware.py check FIRMWARE.bin [--header FILE]

DESCRIPTION
    A hub with keys in it installs over Wi-Fi only what was signed with one of them. By cable everything still goes on.

    keys    Once. Makes two key pairs: the everyday key, kept on this PC, and a spare, kept offline. Each private key is saved
            in a file that only opens with a password you type. The two public keys are written to include/update_keys.h, and
            the firmware built after that checks updates with them.
    sign    For every release. Adds 80 bytes to the end of a copy of the file, FIRMWARE-signed.bin. The firmware itself
            isn't changed. It asks for the password.
    check   Says whether a file is signed, and with which key.

    THE PRIVATE KEYS NEVER LEAVE YOUR HANDS. Don't put them, or their passwords, into the repository, a chat, an e-mail or a
    cloud folder. Whoever has a key and its password can sign firmware for every hub.

IF A KEY IS LOST
    The everyday key: sign with the spare (--key), and make a new pair for the next release.
    Both: existing hubs take no more updates over Wi-Fi. Each has to be flashed once by cable.
    One may have been stolen: make new keys at once, and tell people to update by cable.

OPTIONS
    --spare FOLDER  where the spare goes: a USB stick that then stays in a drawer. Not the drive the everyday key is on.
    --key FILE      the private key. Default: .rhizome-keys/update-key.pem in your home folder
    --header FILE   the public keys. Default: include/update_keys.h beside this tool's folder
    -h, --help      Show this text.

EXAMPLES
    python tools/sign_firmware.py keys --spare E:\\
    python tools/sign_firmware.py sign firmware/rhizome-1.7.0.bin
    python tools/sign_firmware.py check firmware/rhizome-1.7.0-signed.bin

NEEDS
    Python 3.8 and the package "cryptography":  python -m pip install cryptography
"""
import argparse, getpass, os, re, sys
from pathlib import Path

try:
    from cryptography.exceptions import InvalidSignature
    from cryptography.hazmat.primitives import hashes, serialization as ser
    from cryptography.hazmat.primitives.asymmetric import ec, utils
except ImportError:
    ec = None

TEXT, SIZE = b"RHIZOME-SIGNED-1", 80                 # the same as in include/update_core.h
HOME_KEY = Path.home() / ".rhizome-keys" / "update-key.pem"
HEADER = Path(__file__).resolve().parent.parent / "include" / "update_keys.h"
MIN_PASSWORD = 12


def stop(text):
    sys.exit(text)


def in_repo(path):
    return any((p / ".git").exists() for p in Path(path).resolve().parents)


def drive(path):
    p = Path(path).resolve()
    while not p.exists():
        p = p.parent
    return os.stat(p).st_dev


def point(key):
    return key.public_bytes(ser.Encoding.X962, ser.PublicFormat.UncompressedPoint)


def new_password(what):
    while True:
        a = getpass.getpass(f"New password for the {what} (hidden, at least {MIN_PASSWORD} characters): ")
        if len(a) < MIN_PASSWORD:
            print("  Too short.")
        elif a != getpass.getpass("  The same again: "):
            print("  They differ.")
        else:
            return a.encode()


def load(path):
    try:
        data = Path(path).read_bytes()
    except OSError:
        stop(f"No key at {path}. Make one with: sign_firmware.py keys")
    try:
        k = ser.load_pem_private_key(data, getpass.getpass(f"Password for {Path(path).name} (hidden): ").encode())
    except (ValueError, TypeError):
        stop("Wrong password, or not a key file.")
    if not isinstance(k, ec.EllipticCurvePrivateKey) or k.curve.name != "secp256r1":
        stop("That is another kind of key.")
    return k


def signature(key, data):
    r, s = utils.decode_dss_signature(key.sign(data, ec.ECDSA(hashes.SHA256())))
    return r.to_bytes(32, "big") + s.to_bytes(32, "big")


def good(pub, sig, data):
    r, s = int.from_bytes(sig[:32], "big"), int.from_bytes(sig[32:], "big")
    try:
        ec.EllipticCurvePublicKey.from_encoded_point(ec.SECP256R1(), pub).verify(utils.encode_dss_signature(r, s), data, ec.ECDSA(hashes.SHA256()))
        return True
    except (InvalidSignature, ValueError):
        return False


def header_keys(path):
    try:
        text = Path(path).read_text(encoding="utf-8")
    except OSError:
        stop(f"No public keys at {path}.")
    if re.search(r"#define UPDATE_KEYS 0\b", text):
        return []
    rows = re.findall(r"\{((?:0x[0-9a-f]{2},? ?)+)\}", re.sub(r"\n\s*", " ", text))
    return [bytes(int(x, 16) for x in re.findall(r"0x([0-9a-f]{2})", r)) for r in rows]


def write_header(path, keys):
    rows = []
    for name, k in zip(("The everyday key", "The spare"), keys):
        h = [f"0x{b:02x}" for b in k]
        rows.append(f"  // {name}\n  {{" + ",\n   ".join(", ".join(h[i:i + 16]) for i in range(0, 65, 16)) + "}")
    Path(path).parent.mkdir(parents=True, exist_ok=True)
    Path(path).write_text("""// The public keys that updates over Wi-Fi are checked with. Written by tools/sign_firmware.py. These are no secret: they can
// only check a signature, not make one.
#pragma once
#include <stdint.h>
#define UPDATE_KEYS """ + str(len(keys)) + "\nstatic const uint8_t UPDATE_KEY[UPDATE_KEYS][65] = {\n" + ",\n".join(rows) + "\n};\n", encoding="utf-8", newline="\n")


def make_keys(a):
    main, spare = Path(a.key), Path(a.spare) / "rhizome-update-key-SPARE.pem"
    if not Path(a.spare).is_dir():
        stop(f"{a.spare} isn't there. Plug in the USB stick, and give its folder.")
    for p in (main, spare):
        if p.exists():
            stop(f"{p} exists already. A key is never overwritten: hubs may depend on it.")
        if in_repo(p):
            stop(f"{p} is inside a repository. A private key must not be there.")
    if drive(main.parent) == drive(spare.parent) and not a.same_drive:
        stop("The spare would be on the same drive as the everyday key, and be lost with it. Use a USB stick.")
    keys = []
    for what, p in (("everyday key", main), ("spare", spare)):
        k = ec.generate_private_key(ec.SECP256R1())
        pw = new_password(what)
        pem = k.private_bytes(ser.Encoding.PEM, ser.PrivateFormat.PKCS8, ser.BestAvailableEncryption(pw))
        p.parent.mkdir(parents=True, exist_ok=True)
        fd = os.open(p, os.O_WRONLY | os.O_CREAT | os.O_EXCL | getattr(os, "O_BINARY", 0), 0o600)
        with os.fdopen(fd, "wb") as f:
            f.write(pem)
            f.flush()
            os.fsync(f.fileno())
        back = ser.load_pem_private_key(p.read_bytes(), pw)      # what is on the drive really opens and signs
        pub = point(k.public_key())
        if not good(pub, signature(back, b"test"), b"test"):
            stop(f"{p} doesn't work. Delete it and start again.")
        keys.append(pub)
        print(f"  Saved: {p}")
    write_header(a.header, keys)
    if header_keys(a.header) != keys:
        stop("The public keys weren't written correctly.")
    print(f"  Public keys: {a.header}\n\nNow take the USB stick out and put it in a safe place. Write the passwords down on paper, away from")
    print("the stick, or keep them in a password manager. Nobody can recover them, and nobody should ever ask you for them.")


def split(data):
    return (data[:-SIZE], data[-64:]) if len(data) > SIZE and data[-SIZE:-64] == TEXT else (data, None)


def describe(data):
    m = re.search(rb"RHIZOME-FW:([0-9a-z.\-]{1,15});BOARD:(\w+);", data)
    if data[:1] != b"\xe9" or not m:
        stop("That isn't a Rhizome firmware file.")
    return m[1].decode(), m[2].decode()


def which(keys, sig, body):
    for name, k in zip(("the everyday key", "the spare"), keys):
        if good(k, sig, body):
            return name
    return None


def sign(a):
    src = Path(a.file)
    data = src.read_bytes()
    body, sig = split(data)
    version, board = describe(body)
    keys = header_keys(a.header)
    if not keys:
        stop(f"There are no public keys in {a.header} yet. Run: sign_firmware.py keys")
    if sig:
        stop(f"{src.name} is signed already.")
    k = load(a.key)
    if point(k.public_key()) not in keys:
        stop("This key isn't one of the hubs' two keys. They would refuse the file.")
    out = src.with_name(src.stem + "-signed.bin")
    new = body + TEXT + signature(k, body)
    if not which(keys, new[-64:], new[:-SIZE]):
        stop("The signature came out wrong. Nothing was written.")
    out.write_bytes(new)
    print(f"Rhizome {version} for {board}, signed: {out}")


def check(a):
    body, sig = split(Path(a.file).read_bytes())
    version, board = describe(body)
    name = which(header_keys(a.header), sig, body) if sig else None
    print(f"Rhizome {version} for {board}: " + (f"signed with {name}." if name else "THE SIGNATURE IS WRONG." if sig else "not signed."))
    return 0 if name else 1


def main():
    if len(sys.argv) < 2 or "-h" in sys.argv[1:] or "--help" in sys.argv[1:]:
        print(__doc__)
        return 0
    p = argparse.ArgumentParser(usage="python tools/sign_firmware.py keys | sign FILE | check FILE; --help shows the manual")
    s = p.add_subparsers(dest="do", required=True)
    for name in ("keys", "sign", "check"):
        q = s.add_parser(name)
        q.add_argument("--header", default=str(HEADER))
        if name != "check":
            q.add_argument("--key", default=str(HOME_KEY))
        if name == "keys":
            q.add_argument("--spare", required=True)
            q.add_argument("--same-drive", action="store_true", help=argparse.SUPPRESS)      # for the test only
        else:
            q.add_argument("file")
    a = p.parse_args()
    if not ec:
        stop("The package \"cryptography\" is missing. Run: python -m pip install cryptography")
    return {"keys": make_keys, "sign": sign, "check": check}[a.do](a)


if __name__ == "__main__":
    sys.exit(main() or 0)
