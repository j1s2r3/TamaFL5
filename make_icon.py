#!/usr/bin/env python3
"""Recreate the 10x10 app icon tamafi_10px.png used by application.fam.

Git hosting tools that only accept text can corrupt binary files, so the
icon is stored here as hex and written out byte-for-byte.
Run:  python3 make_icon.py
"""
import hashlib
import pathlib

ICON_HEX = (
    "89504e470d0a1a0a0000000d494844520000000a0000000a0100000000a549f210"
    "000000204944415478da63f87f80e1c00186060786490e20721e98011459ebc0f0"
    "ff0000acf20b6e51bfa7e40000000049454e44ae426082"
)
ICON_MD5 = "efda782b800768b1b75b23c527c8b407"

def main() -> None:
    data = bytes.fromhex(ICON_HEX)
    md5 = hashlib.md5(data).hexdigest()
    if md5 != ICON_MD5:
        raise SystemExit(f"icon checksum mismatch: {md5}")
    out = pathlib.Path(__file__).with_name("tamafi_10px.png")
    out.write_bytes(data)
    print(f"wrote {out.name} ({len(data)} bytes, md5 {md5})")

if __name__ == "__main__":
    main()
