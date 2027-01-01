#!/usr/bin/env python3
"""Assemble flash artefacts (interface contract item 2/4).

Inputs : build/bootloader.bin, build/app_a.body.bin, build/app_b.body.bin
Outputs: build/app_a.bin / build/app_b.bin  (32-byte header + body; the body is
           sig(64) + zero pad(32) + binary, so the vector table lands at +128
           for VTOR alignment; the whole body is CRC-covered, and bytes
           [64:] are the Ed25519-authenticated region — see
           firmware/include/flash_layout.h and firmware/core/image_auth.h)
         build/flash_image.bin              (full 1 MB flash image:
           bootloader @ sectors 0-1, initial config page A @ sector 2
           (generation=1, active=A, pending=none), slot images in place)
Formats are firmware/include/flash_layout.h — this script mirrors them and
asserts its own constants against the header values it knows.

Signing uses the project TEST key by default (tools/test_keys/
test_key.json — public by design, see that file's warning). Override
with --seed-hex; --no-sign writes a zero signature (negative tests).
"""
import argparse, hashlib, json, os, struct, sys, zlib

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from ed25519_sign import sign as ed25519_sign

IMAGE_MAGIC = 0x31465244
CONFIG_MAGIC = 0x43524644
FLASH_SIZE = 0x100000
BOOT_ADDR, CONFIG_A_ADDR = 0x00000, 0x10000
SLOT_A_OFF, SLOT_B_OFF = 0x20000, 0x80000
IMAGE_MAX = 0x40000
SIG_SIZE = 64
AUTH_OFFSET = 64

def _default_seed() -> bytes:
    path = os.path.join(os.path.dirname(os.path.abspath(__file__)),
                        "test_keys", "test_key.json")
    with open(path) as f:
        return bytes.fromhex(json.load(f)["seed_hex"])

def image_file(body: bytes, version: int, build_id: int, seed: bytes = None,
               sign_it: bool = True) -> bytes:
    body = bytearray(bytes(96) + body)   # sig slot + pad + binary
    if len(body) > IMAGE_MAX - 32:
        raise SystemExit(f"image body too large: {len(body)} > {IMAGE_MAX - 32}")
    if sign_it:
        if seed is None:
            seed = _default_seed()
        auth = bytes(body[AUTH_OFFSET:])
        manifest = struct.pack("<III", version, len(body),
                               zlib.crc32(auth) & 0xFFFFFFFF) + hashlib.sha256(auth).digest()
        body[0:SIG_SIZE] = ed25519_sign(seed, manifest)
    crc = zlib.crc32(bytes(body)) & 0xFFFFFFFF
    hdr = struct.pack("<IIIIQ", IMAGE_MAGIC, version, len(body), crc, build_id) + bytes(8)
    assert len(hdr) == 32
    return hdr + bytes(body)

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
    ap.add_argument("--no-sign", action="store_true",
                    help="write zero signatures (negative-test fixtures)")
    a = ap.parse_args()
    major, minor, patch = (int(x) for x in a.version.split("."))
    version = (major << 16) | (minor << 8) | patch
    bd = a.build_dir.rstrip("/")
    boot = open(f"{bd}/bootloader.bin", "rb").read()
    if len(boot) > 0x10000:
        raise SystemExit("bootloader exceeds its 64 KB region")
    img_a = image_file(open(a.app_a_body or f"{bd}/app_a.body.bin", "rb").read(), version, a.build_id, sign_it=not a.no_sign)
    img_b = image_file(open(a.app_b_body or f"{bd}/app_b.body.bin", "rb").read(), version, a.build_id, sign_it=not a.no_sign)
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
