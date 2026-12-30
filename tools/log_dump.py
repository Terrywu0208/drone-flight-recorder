#!/usr/bin/env python3
"""log_dump — decode the flight log out of a flash image file.

Reads the log sector (flash_layout.h: LOG_REGION at flash offset
0xC0000, 8-byte header of generation + erase_count, then framed
records seq|timestamp_ms|type|length|payload|crc16-CCITT), applies
the same rules as the firmware boot scan (sequential decode, resync
past torn residue), and prints one line per record plus a summary.

Usage: tools/log_dump.py IMAGE [--offset 0xC0000] [--raw]
Exit code is 0 when the sector header is plausible, 2 otherwise.
"""
import argparse
import struct
import sys

FLASH_BASE = 0x08000000
LOG_OFFSET = 0xC0000
LOG_SIZE = 0x40000
MAX_PAYLOAD = 64
TYPE_NAMES = {0x01: "SENSOR", 0xF0: "FAULT"}


def crc16_ccitt(data: bytes) -> int:
    crc = 0xFFFF
    for b in data:
        crc ^= b << 8
        for _ in range(8):
            crc = ((crc << 1) ^ 0x1021) & 0xFFFF if crc & 0x8000 else (crc << 1) & 0xFFFF
    return crc


def decode_at(buf: bytes, off: int):
    """(record_dict, frame_len) or None — mirrors firmware record_decode."""
    if off + 12 > len(buf):
        return None
    seq, ts = struct.unpack_from("<II", buf, off)
    typ, length = buf[off + 8], buf[off + 9]
    if length > MAX_PAYLOAD or off + 10 + length + 2 > len(buf):
        return None
    frame = buf[off:off + 10 + length]
    want = struct.unpack_from("<H", buf, off + 10 + length)[0]
    if crc16_ccitt(frame) != want:
        return None
    return ({"seq": seq, "ts_ms": ts, "type": typ,
             "payload": buf[off + 10:off + 10 + length]}, 10 + length + 2)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("image")
    ap.add_argument("--offset", type=lambda x: int(x, 0), default=LOG_OFFSET,
                    help="log sector offset inside the file (default 0xC0000)")
    ap.add_argument("--raw", action="store_true", help="payload as hex (default: decode SENSOR/FAULT)")
    args = ap.parse_args()

    data = open(args.image, "rb").read()
    sector = data[args.offset:args.offset + LOG_SIZE]
    if len(sector) < LOG_SIZE:
        print("image too small for a full log sector", file=sys.stderr)
        return 2
    gen, ec = struct.unpack_from("<II", sector, 0)
    if gen == 0 or gen >= 100000 or ec >= 100000:
        print(f"log sector header implausible (generation={gen}, erase_count={ec}); "
              "sector is erased, corrupt, or not a log sector", file=sys.stderr)
        return 2
    print(f"log sector: generation={gen} erase_count={ec}")

    off, count, skipped = 8, 0, 0
    while off + 12 <= LOG_SIZE:
        got = decode_at(sector, off)
        if got:
            rec, n = got
            count += 1
            if args.raw or rec["type"] not in TYPE_NAMES:
                desc = rec["payload"].hex()
            elif rec["type"] == 0x01 and len(rec["payload"]) == 12:
                t, p, h = struct.unpack("<iII", rec["payload"])
                desc = f"temp_c={t / 100:.2f} press_pa={p} hum_rh={h / 1024:.2f}"
            else:
                desc = f"fault_code={rec['payload'][0]}" if rec["payload"] else "?"
            print(f"seq={rec['seq']} ts_ms={rec['ts_ms']} "
                  f"type={TYPE_NAMES.get(rec['type'], hex(rec['type']))} {desc}")
            off += n
            continue
        if all(b == 0xFF for b in sector[off:]):
            break
        skipped += 1
        off += 1  # resync, like the firmware scan
    print(f"records={count} resync_skipped_bytes={skipped}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
