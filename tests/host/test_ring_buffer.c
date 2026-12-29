#include "unity.h"
#include "ring_buffer.h"
#include <string.h>

static uint8_t storage[64];
static ring_buffer_t rb;

static void test_write_read_roundtrip(void)
{
    ring_buffer_init(&rb, storage, sizeof storage);
    const uint8_t in[5] = {1, 2, 3, 4, 5};
    uint8_t out[5] = {0};
    TEST_ASSERT_EQUAL_UINT32(5, ring_buffer_write(&rb, in, 5));
    TEST_ASSERT_EQUAL_UINT32(5, ring_buffer_count(&rb));
    TEST_ASSERT_EQUAL_UINT32(5, ring_buffer_read(&rb, out, 5));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(in, out, 5);
    TEST_ASSERT_EQUAL_UINT32(0, ring_buffer_count(&rb));
}

static void test_wraparound(void)
{
    ring_buffer_init(&rb, storage, sizeof storage);
    uint8_t in[64], out[64];
    for (int i = 0; i < 64; i++) in[i] = (uint8_t)i;
    TEST_ASSERT_EQUAL_UINT32(64, ring_buffer_write(&rb, in, 64));
    TEST_ASSERT_EQUAL_UINT32(48, ring_buffer_read(&rb, out, 48));
    for (int i = 0; i < 32; i++) in[i] = (uint8_t)(0xA0 + i);
    TEST_ASSERT_EQUAL_UINT32(32, ring_buffer_write(&rb, in, 32));
    TEST_ASSERT_EQUAL_UINT32(48, ring_buffer_read(&rb, out, 48));
    for (int i = 0; i < 16; i++) TEST_ASSERT_EQUAL_UINT8(48 + i, out[i]);
    for (int i = 0; i < 32; i++) TEST_ASSERT_EQUAL_UINT8(0xA0 + i, out[16 + i]);
}

static void test_full_drops_are_counted(void)
{
    ring_buffer_init(&rb, storage, sizeof storage);
    uint8_t in[80];
    memset(in, 0x5A, sizeof in);
    TEST_ASSERT_EQUAL_UINT32(64, ring_buffer_write(&rb, in, 80));
    TEST_ASSERT_EQUAL_UINT32(16, ring_buffer_dropped(&rb));
    TEST_ASSERT_EQUAL_UINT32(0, ring_buffer_free(&rb));
}

static void test_read_empty(void)
{
    ring_buffer_init(&rb, storage, sizeof storage);
    uint8_t out[4];
    TEST_ASSERT_EQUAL_UINT32(0, ring_buffer_read(&rb, out, 4));
}

void suite_ring_buffer(void)
{
    RUN_TEST(test_write_read_roundtrip);
    RUN_TEST(test_wraparound);
    RUN_TEST(test_full_drops_are_counted);
    RUN_TEST(test_read_empty);
}
