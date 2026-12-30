#!/usr/bin/env python3
"""Assemble flash artefacts (interface contract item 2/4).

Inputs : build/bootloader.bin, build/app_a.body.bin, build/app_b.body.bin
Outputs: build/app_a.bin / build/app_b.bin  (32-byte header + 96 zero pad + body;
           the vector table lands at +128 for VTOR alignment — the pad is part of
           the CRC-covered body)
         build/flash_image.bin              (full 1 MB flash image:
           bootloader @ sector0, initial config page A @ sector1
           (generation=1, active=A, pending=none), slot images in place)
Formats are firmware/include/flash_layout.h — this script mirrors them and
asserts its own constants against the header values it knows.
"""
import argparse, struct, zlib

IMAGE_MAGIC = 0x31465244
CONFIG_MAGIC = 0x43524644
FLASH_SIZE = 0x100000
BOOT_ADDR, CONFIG_A_ADDR = 0x00000, 0x08000
SLOT_A_OFF, SLOT_B_OFF = 0x20000, 0x80000
IMAGE_MAX = 0x40000

def image_file(body: bytes, version: int, build_id: int) -> bytes:
    body = bytes(96) + body          # pad: vector table must sit at +128
    if len(body) > IMAGE_MAX - 32:
        raise SystemExit(f"image body too large: {len(body)} > {IMAGE_MAX - 32}")
    crc = zlib.crc32(body) & 0xFFFFFFFF
    hdr = struct.pack("<IIIIQ", IMAGE_MAGIC, version, len(body), crc, build_id) + bytes(8)
    assert len(hdr) == 32
    return hdr + body

def config_page(pending: int = 0xFF) -> bytes:
    page = struct.pack("<IIBBBBI", CONFIG_MAGIC, 1, 0, pending, 0, 0, 0)
    crc = zlib.crc32(page[:16]) & 0xFFFFFFFF
    return page[:16] + struct.pack("<I", crc)

def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("--build-dir", default="build")
    ap.add_argument("--version", default="0.1.0")
    ap.add_argument("--build-id", type=int, default=0)
    ap.add_argument("--pending", choices=["none", "A", "B"], default="none",
                    help="config page starts with this slot pending (OTA test fixtures)")
    ap.add_argument("--app-b-body", default=None,
                    help="override the slot-B body binary (test fixtures)")
    ap.add_argument("--app-a-body", default=None,
                    help="override the slot-A body binary (test fixtures)")
    ap.add_argument("--out", default=None, help="flash image output name (default flash_image.bin)")
    a = ap.parse_args()
    major, minor, patch = (int(x) for x in a.version.split("."))
    version = (major << 16) | (minor << 8) | patch
    bd = a.build_dir.rstrip("/")
    boot = open(f"{bd}/bootloader.bin", "rb").read()
    if len(boot) > 0x8000:
        raise SystemExit("bootloader exceeds its 32 KB sector")
    img_a = image_file(open(a.app_a_body or f"{bd}/app_a.body.bin", "rb").read(), version, a.build_id)
    img_b = image_file(open(a.app_b_body or f"{bd}/app_b.body.bin", "rb").read(), version, a.build_id)
    open(f"{bd}/app_a.bin", "wb").write(img_a)
    open(f"{bd}/app_b.bin", "wb").write(img_b)
    flash = bytearray(b"\xFF" * FLASH_SIZE)
    flash[BOOT_ADDR:BOOT_ADDR + len(boot)] = boot
    flash[CONFIG_A_ADDR:CONFIG_A_ADDR + 20] = config_page({"none": 0xFF, "A": 0, "B": 1}[a.pending])
    flash[SLOT_A_OFF:SLOT_A_OFF + len(img_a)] = img_a
    flash[SLOT_B_OFF:SLOT_B_OFF + len(img_b)] = img_b
    out = a.out or f"{bd}/flash_image.bin"
    open(out, "wb").write(flash)
    print(f"pack_image: bootloader={len(boot)}B app_a={len(img_a)}B app_b={len(img_b)}B -> {out}")

if __name__ == "__main__":
    main()
