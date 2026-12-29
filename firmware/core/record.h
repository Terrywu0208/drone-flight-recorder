/* record — self-framing flight-log records (format in flash_layout.h).
 * encode: seq | timestamp_ms | type | length | payload | crc16.
 * scan:   resynchronising decoder for the boot-time flash_log scan — given a
 *         buffer and offset, either decode one record or report how many
 *         bytes to skip to reach the next plausible record start.
 */
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include "flash_layout.h"

typedef struct {
    uint32_t seq;
    uint32_t timestamp_ms;
    uint8_t  type;
    uint8_t  length;                 /* payload length, <= RECORD_MAX_PAYLOAD */
    uint8_t  payload[RECORD_MAX_PAYLOAD];
} record_t;

/* Serialise into out (>= RECORD_HEADER_SIZE + length + RECORD_CRC_SIZE).
 * Returns total bytes written, or 0 if the payload is too large. */
size_t record_encode(const record_t *rec, uint8_t *out);

/* Decode one record at buf[0..avail). Returns bytes consumed (>0) on
 * success, 0 if more data is needed / no valid record starts here. */
size_t record_decode(const uint8_t *buf, size_t avail, record_t *rec);

/* Find the next offset >= start at which a valid record begins, or -1. */
long record_resync(const uint8_t *buf, size_t avail, size_t start);
