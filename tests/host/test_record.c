#include "unity.h"
#include "record.h"
#include <string.h>

static void test_encode_decode_roundtrip(void)
{
    record_t in = { .seq = 42, .timestamp_ms = 123456, .type = 1, .length = 4,
                    .payload = {0xDE, 0xAD, 0xBE, 0xEF} };
    uint8_t buf[128];
    size_t n = record_encode(&in, buf);
    TEST_ASSERT_EQUAL_UINT32(RECORD_HEADER_SIZE + 4 + RECORD_CRC_SIZE, n);
    record_t out;
    TEST_ASSERT_EQUAL_UINT32(n, record_decode(buf, n, &out));
    TEST_ASSERT_EQUAL_UINT32(42, out.seq);
    TEST_ASSERT_EQUAL_UINT32(123456, out.timestamp_ms);
    TEST_ASSERT_EQUAL_UINT8(1, out.type);
    TEST_ASSERT_EQUAL_UINT8(4, out.length);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(in.payload, out.payload, 4);
}

static void test_decode_rejects_corrupt_crc(void)
{
    record_t in = { .seq = 1, .timestamp_ms = 0, .type = 2, .length = 2,
                    .payload = {1, 2} };
    uint8_t buf[128];
    size_t n = record_encode(&in, buf);
    buf[5] ^= 0xFF; /* flip a timestamp byte */
    record_t out;
    TEST_ASSERT_EQUAL_UINT32(0, record_decode(buf, n, &out));
}

static void test_resync_skips_garbage(void)
{
    record_t in = { .seq = 7, .timestamp_ms = 99, .type = 3, .length = 1,
                    .payload = {0x77} };
    uint8_t buf[128];
    memset(buf, 0x00, 10); /* garbage prefix that must not decode */
    size_t n = record_encode(&in, buf + 10);
    TEST_ASSERT(n > 0);
    long off = record_resync(buf, 10 + n, 0);
    TEST_ASSERT_EQUAL_INT(10, (int)off);
    record_t out;
    TEST_ASSERT(record_decode(buf + off, 10 + n - (size_t)off, &out) > 0);
    TEST_ASSERT_EQUAL_UINT32(7, out.seq);
}

static void test_encode_rejects_oversize_payload(void)
{
    record_t in = { .seq = 0, .timestamp_ms = 0, .type = 0,
                    .length = RECORD_MAX_PAYLOAD + 1 };
    uint8_t buf[256];
    TEST_ASSERT_EQUAL_UINT32(0, record_encode(&in, buf));
}

void suite_record(void)
{
    RUN_TEST(test_encode_decode_roundtrip);
    RUN_TEST(test_decode_rejects_corrupt_crc);
    RUN_TEST(test_resync_skips_garbage);
    RUN_TEST(test_encode_rejects_oversize_payload);
}
