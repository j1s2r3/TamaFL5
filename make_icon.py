#!/usr/bin/env python3
"""Recreate the 10x10 app icon tamafl5_10px.png used by application.fam.

Git hosting tools that only accept text can corrupt binary files, so the
icon is stored here as hex and written out byte-for-byte.
Run:  python3 make_icon.py
"""
import hashlib
import pathlib

ICON_HEX = (
    "89504e470d0a1a0a0000000d494844520000000a0000000a0100000000a549f2"
    "10000000214944415478da63b87780e1ed01860307181a1c18263980c8790e20"
    "2e507c9e0300bee40bf86f3bfaa30000000049454e44ae426082"
)
ICON_MD5 = "5327c5ed2c889964726a68a14b18896c"

def main() -> None:
    data = bytes.fromhex(ICON_HEX)
    md5 = hashlib.md5(data).hexdigest()
    if md5 != ICON_MD5:
        raise SystemExit(f"icon checksum mismatch: {md5}")
    out = pathlib.Path(__file__).with_name("tamafl5_10px.png")
    out.write_bytes(data)
    print(f"wrote {out.name} ({len(data)} bytes, md5 {md5})")

if __name__ == "__main__":
    main()
