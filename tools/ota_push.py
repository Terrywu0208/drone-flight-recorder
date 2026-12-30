#!/usr/bin/env python3
"""ota_push — host side of the OTA wire protocol (docs/uart-protocol.md).

Sends a headered image produced by tools/pack_image.py (build/app_*.bin)
to a running device over serial: OTA_BEGIN, D<hex> lines of 64 body
bytes, OTA_END, waiting for OTA_ACK progress lines and the final
OTA_VERIFY_OK / OTA_PENDING_SET markers. The body sent is the image
minus its 32-byte header; the device rebuilds the header itself.

The protocol logic is transport-free (class OtaSession works on any
object with write(bytes) and readline() -> bytes) so it can be
unit-exercised without hardware; --port uses pyserial.

Usage: ota_push.py --port /dev/ttyACM0 --image build/app_b.bin
       ota_push.py --check build/app_b.bin   (parse + report only)
"""
import argparse
import struct
import sys

CHUNK = 64
HEADER = struct.Struct("<IIIIQ")   # magic, version, length, crc32, build_id
MAGIC = 0x31465244                  # "DFR1"


def load_image(path):
    data = open(path, "rb").read()
    magic, version, length, crc, _build = HEADER.unpack(data[:HEADER.size])
    if magic != MAGIC:
        raise SystemExit(f"{path}: bad magic {magic:#x} (not a pack_image output)")
    body = data[32:32 + length]
    if len(body) != length:
        raise SystemExit(f"{path}: truncated body")
    return body, version, crc


class OtaSession:
    def __init__(self, stream):
        self.stream = stream

    def _send_line(self, line):
        self.stream.write((line + "\n").encode())

    def _wait_for(self, *needles):
        while True:
            raw = self.stream.readline()
            if not raw:
                raise SystemExit(f"device went silent waiting for {needles}")
            line = raw.decode(errors="replace").strip()
            if "OTA_ERROR" in line:
                raise SystemExit(f"device aborted: {line}")
            if any(n in line for n in needles):
                return line

    def push(self, body, version, crc):
        self._send_line(f"OTA_BEGIN {len(body)} {crc:08x} {version}")
        print(" <-", self._wait_for("OTA_BEGIN slot="))
        sent = 0
        while sent < len(body):
            chunk = body[sent:sent + CHUNK]
            self._send_line("D" + chunk.hex())
            sent += len(chunk)
            if sent == len(body) or sent // 1024 != (sent - len(chunk)) // 1024:
                print(" <-", self._wait_for(f"OTA_ACK {sent}"))
        self._send_line("OTA_END")
        print(" <-", self._wait_for("OTA_VERIFY_OK", "OTA_VERIFY_FAIL"))
        print(" <-", self._wait_for("OTA_PENDING_SET"))
        print(" <-", self._wait_for("OTA_DONE"))
        print("push complete: image pending; it boots (and must confirm) "
              "on the next reset")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--port")
    ap.add_argument("--baud", type=int, default=115200)
    ap.add_argument("--image", required=True)
    ap.add_argument("--check", action="store_true",
                    help="parse the image and print its header, then exit")
    a = ap.parse_args()
    body, version, crc = load_image(a.image)
    print(f"{a.image}: body {len(body)} B, crc32 {crc:08x}, "
          f"version {version >> 16}.{(version >> 8) & 0xFF}.{version & 0xFF}")
    if a.check:
        return
    if not a.port:
        raise SystemExit("--port is required for an actual push")
    import serial  # pyserial; only needed for real hardware
    with serial.Serial(a.port, a.baud, timeout=30) as ser:
        OtaSession(ser).push(body, version, crc)


if __name__ == "__main__":
    main()
