#include "unity.h"
#include "health.h"
#include "jitter.h"

static void test_stale_latches_at_threshold_and_clears(void)
{
    health_t h; health_init(&h);
    for (uint32_t i = 0; i < HEALTH_STALE_THRESHOLD - 1; i++)
        health_sensor_feed(&h, true, 0xABCD);
    TEST_ASSERT_FALSE(h.stale);
    health_sensor_feed(&h, true, 0xABCD);
    TEST_ASSERT_TRUE(h.stale);
    TEST_ASSERT_EQUAL_UINT32(1, h.stale_episodes);
    health_sensor_feed(&h, true, 0xABCE);      /* differing read clears */
    TEST_ASSERT_FALSE(h.stale);
}

static void test_changing_values_never_stale(void)
{
    health_t h; health_init(&h);
    for (uint32_t i = 0; i < 10000; i++)
        health_sensor_feed(&h, true, i);
    TEST_ASSERT_FALSE(health_fault(&h));
    TEST_ASSERT_EQUAL_UINT32(0, h.stale_episodes);
}

static void test_no_data_latches_and_recovers(void)
{
    health_t h; health_init(&h);
    for (uint32_t i = 0; i < HEALTH_NO_DATA_THRESHOLD; i++)
        health_sensor_feed(&h, false, 0);
    TEST_ASSERT_TRUE(h.no_data);
    TEST_ASSERT_EQUAL_UINT32(1, h.no_data_episodes);
    health_sensor_feed(&h, true, 42);
    TEST_ASSERT_FALSE(h.no_data);
}

static void test_jitter_percentiles(void)
{
    static uint32_t storage[100];
    static uint32_t scratch[100];
    jitter_t j; jitter_init(&j, storage, 100);
    for (uint32_t i = 1; i <= 100; i++) jitter_add(&j, i);
    TEST_ASSERT_EQUAL_UINT32(50, jitter_percentile(&j, scratch, 50));
    TEST_ASSERT_EQUAL_UINT32(99, jitter_percentile(&j, scratch, 99));
    TEST_ASSERT_EQUAL_UINT32(100, j.max);
    /* wrap: add 50 samples of 1000 -> stored window is 51..100 + 50x1000 */
    for (int i = 0; i < 50; i++) jitter_add(&j, 1000);
    TEST_ASSERT_EQUAL_UINT32(1000, jitter_percentile(&j, scratch, 99));
    TEST_ASSERT_EQUAL_UINT32(75, jitter_percentile(&j, scratch, 25));
}

void suite_health_jitter(void)
{
    RUN_TEST(test_stale_latches_at_threshold_and_clears);
    RUN_TEST(test_changing_values_never_stale);
    RUN_TEST(test_no_data_latches_and_recovers);
    RUN_TEST(test_jitter_percentiles);
}
