#!/usr/bin/env python3
"""Create a flash image with one slot's image deliberately corrupted —
the regression fixture for the corrupt-image fallback tests.
Usage: corrupt_image.py <in.bin> <out.bin> <A|B> <body|magic|crc>"""
import sys

SLOT_OFF = {"A": 0x20000, "B": 0x80000}

def main() -> None:
    src, dst, slot, kind = sys.argv[1], sys.argv[2], sys.argv[3], sys.argv[4]
    data = bytearray(open(src, "rb").read())
    off = SLOT_OFF[slot]
    if kind == "body":      # flip one byte inside the image body -> bad_crc
        data[off + 128 + 0x40] ^= 0xFF   # past header region + vector table: a code byte
    elif kind == "magic":   # break the header magic -> bad_header
        data[off] ^= 0xFF
    elif kind == "crc":     # zero the stored CRC field -> bad_crc
        data[off + 12:off + 16] = b"\x00" * 4
    else:
        raise SystemExit(f"unknown corruption kind: {kind}")
    open(dst, "wb").write(data)
    print(f"corrupt_image: slot {slot} {kind} -> {dst}")

if __name__ == "__main__":
    main()
