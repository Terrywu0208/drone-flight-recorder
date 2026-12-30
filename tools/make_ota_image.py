#!/usr/bin/env python3
"""Wrap a raw body binary into a headered OTA image (build/ota_image.bin)
using pack_image's own image_file() so the pad/CRC rules cannot drift."""
import importlib.util, sys

spec = importlib.util.spec_from_file_location("pack_image", "tools/pack_image.py")
pack = importlib.util.module_from_spec(spec)
spec.loader.exec_module(pack)

body = open(sys.argv[1], "rb").read()
version = (0 << 16) | (2 << 8) | 0     # 0.2.0
img = pack.image_file(body, version, 0)
open(sys.argv[2], "wb").write(img)
print(f"make_ota_image: body={len(body)}B image={len(img)}B -> {sys.argv[2]}")
