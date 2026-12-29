#include "record.h"
#include "crc.h"
#include <string.h>

static void put_u32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24);
}
static uint32_t get_u32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

size_t record_encode(const record_t *rec, uint8_t *out)
{
    if (rec->length > RECORD_MAX_PAYLOAD) return 0;
    put_u32(out + 0, rec->seq);
    put_u32(out + 4, rec->timestamp_ms);
    out[8] = rec->type;
    out[9] = rec->length;
    memcpy(out + RECORD_HEADER_SIZE, rec->payload, rec->length);
    uint16_t crc = crc16_ccitt(out, RECORD_HEADER_SIZE + rec->length);
    size_t total = RECORD_HEADER_SIZE + rec->length;
    out[total] = (uint8_t)crc;
    out[total + 1] = (uint8_t)(crc >> 8);
    return total + RECORD_CRC_SIZE;
}

size_t record_decode(const uint8_t *buf, size_t avail, record_t *rec)
{
    if (avail < RECORD_HEADER_SIZE + RECORD_CRC_SIZE) return 0;
    uint8_t len = buf[9];
    if (len > RECORD_MAX_PAYLOAD) return 0;
    size_t total = RECORD_HEADER_SIZE + len + RECORD_CRC_SIZE;
    if (avail < total) return 0;
    uint16_t want = crc16_ccitt(buf, RECORD_HEADER_SIZE + len);
    uint16_t got = (uint16_t)buf[total - 2] | ((uint16_t)buf[total - 1] << 8);
    if (want != got) return 0;
    rec->seq = get_u32(buf + 0);
    rec->timestamp_ms = get_u32(buf + 4);
    rec->type = buf[8];
    rec->length = len;
    memcpy(rec->payload, buf + RECORD_HEADER_SIZE, len);
    return total;
}

long record_resync(const uint8_t *buf, size_t avail, size_t start)
{
    record_t scratch;
    for (size_t i = start; i + RECORD_HEADER_SIZE + RECORD_CRC_SIZE <= avail; i++) {
        if (record_decode(buf + i, avail - i, &scratch) > 0)
            return (long)i;
    }
    return -1;
}
