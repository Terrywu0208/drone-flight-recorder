/* crc — CRC16-CCITT (poly 0x1021, init 0xFFFF) and CRC32 (IEEE 802.3,
 * reflected, poly 0xEDB88320, init/xorout 0xFFFFFFFF). Bitwise reference
 * implementations: clarity over speed; table versions only if measured. */
#pragma once
#include <stdint.h>
#include <stddef.h>

uint16_t crc16_ccitt(const uint8_t *data, size_t len);
uint32_t crc32_ieee(const uint8_t *data, size_t len);
/* Running-state variant (no init/final XOR): start at 0xFFFFFFFF,
 * XOR with 0xFFFFFFFF at the end — equals crc32_ieee over the
 * concatenation of all chunks. */
uint32_t crc32_ieee_update(uint32_t crc, const uint8_t *data, size_t len);
