"""Robot library: serve the OTA image (build/ota_image.bin) as wire lines.

Sending is char-by-char via Write Char On Uart: Write Line To Uart
delivers the whole line faster than this UART model's receive path
takes it (bytes are lost), while single chars with emulation time
between them arrive reliably — verified by probe, 2026-12-30."""
import struct
from robot.libraries.BuiltIn import BuiltIn

CHUNK = 64

class ota_lib:
    def __init__(self):
        self.body = b""
        self.version = 0
        self.crc = 0

    def load_ota_image(self, path):
        data = open(path, "rb").read()
        magic, version, length, crc, _build = struct.unpack("<IIIIQ", data[:24])
        assert magic == 0x31465244, "bad image magic"
        self.body = data[32:32 + length]
        assert len(self.body) == length
        self.version = version
        self.crc = crc

    def get_begin_line(self):
        return f"OTA_BEGIN {len(self.body)} {self.crc:08x} {self.version}"

    def get_begin_line_bad_crc(self):
        """OTA_BEGIN with a corrupted declared CRC: the device must
        reject at OTA_END with OTA_VERIFY_FAIL reason=crc."""
        return f"OTA_BEGIN {len(self.body)} {self.crc ^ 0xFF:08x} {self.version}"

    def get_line_count(self):
        return (len(self.body) + CHUNK - 1) // CHUNK

    def get_data_line(self, index):
        chunk = self.body[index * CHUNK:(index + 1) * CHUNK]
        return "D" + chunk.hex()

    def get_ack_after_line(self, index):
        """Expected OTA_ACK text after this line, or '' if none."""
        done = min((index + 1) * CHUNK, len(self.body))
        prev = index * CHUNK
        if done == len(self.body) or done // 1024 != prev // 1024:
            return f"OTA_ACK {done}"
        return ""

    def send_line_chars(self, line):
        bi = BuiltIn()
        for ch in line:
            bi.run_keyword("Write Char On Uart", ch)
        bi.run_keyword("Write Char On Uart", "\n")
