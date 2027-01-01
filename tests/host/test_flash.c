/* flash_if semantics + flash_log recovery: torn writes at both commit
 * phases, resync past residue, sector recycle, header corruption. */
#include "unity.h"
#include "flash_if.h"
#include "flash_log.h"
#include "flash_layout.h"
#include <string.h>

static uint8_t s_flash[0x100000];

static void fresh(void)
{
    flash_if_host_bind(s_flash);
    TEST_ASSERT_EQUAL(0, flash_log_init());
}

static record_t mk(uint32_t seq, uint8_t len)
{
    record_t r;
    r.seq = seq;
    r.timestamp_ms = 1000 + seq;
    r.type = 0x01;
    r.length = len;
    for (uint8_t i = 0; i < len; i++) r.payload[i] = (uint8_t)(seq + i);
    return r;
}

static uint32_t drain_seqs(uint32_t *seqs, uint32_t max)
{
    flash_log_iter_t it;
    flash_log_iter_begin(&it);
    record_t r;
    uint32_t n = 0;
    while (flash_log_iter_next(&it, &r) && n < max) seqs[n++] = r.seq;
    return n;
}

static void test_program_only_clears_bits(void)
{
    flash_if_host_bind(s_flash);
    uint8_t v = 0x0F, w = 0xF0, out = 0;
    TEST_ASSERT_EQUAL(0, flash_if_program(LOG_REGION_ADDR, &v, 1));
    TEST_ASSERT_EQUAL(0, flash_if_read(LOG_REGION_ADDR, &out, 1));
    TEST_ASSERT_EQUAL_UINT8(0x0F, out);
    TEST_ASSERT_EQUAL(0, flash_if_program(LOG_REGION_ADDR, &w, 1));  /* cannot set bits back */
    TEST_ASSERT_EQUAL(0, flash_if_read(LOG_REGION_ADDR, &out, 1));
    TEST_ASSERT_EQUAL_UINT8(0x00, out);
    TEST_ASSERT_EQUAL(0, flash_if_erase_range(LOG_REGION_ADDR, 1));
    TEST_ASSERT_EQUAL(0, flash_if_read(LOG_REGION_ADDR, &out, 1));
    TEST_ASSERT_EQUAL_UINT8(0xFF, out);
    TEST_ASSERT_EQUAL(1, flash_if_sector_erase_count(7));
    TEST_ASSERT_EQUAL(FLASH_ERR_PARAM, flash_if_program(0x07000000, &v, 1));
}

static void test_torn_budget_truncates(void)
{
    flash_if_host_bind(s_flash);
    uint8_t buf[8] = {1, 2, 3, 4, 5, 6, 7, 8}, out[8];
    flash_if_fault_torn_after(3);
    TEST_ASSERT_EQUAL(FLASH_ERR_TORN, flash_if_program(LOG_REGION_ADDR, buf, 8));
    TEST_ASSERT_EQUAL(0, flash_if_read(LOG_REGION_ADDR, out, 8));
    TEST_ASSERT_EQUAL_UINT8(3, out[2]);
    TEST_ASSERT_EQUAL_UINT8(0xFF, out[3]);
    TEST_ASSERT_EQUAL(0, flash_if_program(LOG_REGION_ADDR + 16, buf, 8));  /* one-shot: disarmed */
}

static void test_append_scan_roundtrip(void)
{
    fresh();
    TEST_ASSERT_EQUAL(1, flash_log_info()->generation);
    for (uint32_t i = 0; i < 3; i++) {
        record_t r = mk(i, 12);
        TEST_ASSERT_EQUAL(0, flash_log_append(&r));
    }
    TEST_ASSERT_EQUAL(0, flash_log_init());   /* simulated reboot */
    TEST_ASSERT_EQUAL(3, flash_log_info()->valid_records);
    uint32_t seqs[4] = { 0 };  /* zero-init: analyzer cannot prove drain fills it */
    TEST_ASSERT_EQUAL(3, drain_seqs(seqs, 4));
    TEST_ASSERT_EQUAL(0, seqs[0]);
    TEST_ASSERT_EQUAL(2, seqs[2]);
}

static void test_torn_body_record_absent_log_intact(void)
{
    fresh();
    record_t r0 = mk(0, 12), r1 = mk(1, 12), r2 = mk(2, 12), r3 = mk(3, 12);
    TEST_ASSERT_EQUAL(0, flash_log_append(&r0));
    TEST_ASSERT_EQUAL(0, flash_log_append(&r1));
    flash_if_fault_torn_after(5);              /* dies 5 bytes into the frame body */
    TEST_ASSERT_EQUAL(FLASH_ERR_TORN, flash_log_append(&r2));
    TEST_ASSERT_EQUAL(0, flash_log_init());    /* reboot */
    TEST_ASSERT_TRUE(flash_log_info()->recovered_dirty);
    TEST_ASSERT_EQUAL(2, flash_log_info()->valid_records);
    TEST_ASSERT_EQUAL(0, flash_log_append(&r3));   /* logging continues past the residue */
    uint32_t seqs[4] = { 0 };  /* zero-init: analyzer cannot prove drain fills it */
    TEST_ASSERT_EQUAL(3, drain_seqs(seqs, 4));
    TEST_ASSERT_EQUAL(3, seqs[2]);             /* seq 2 is absent, 3 is present */
}

static void test_torn_commit_record_absent(void)
{
    fresh();
    record_t r0 = mk(0, 12), r1 = mk(1, 12);
    TEST_ASSERT_EQUAL(0, flash_log_append(&r0));
    /* frame = 24 bytes; phase 1 writes 22, commit writes 2. Budget 23
     * kills power on the second CRC byte. */
    flash_if_fault_torn_after(23);
    TEST_ASSERT_EQUAL(FLASH_ERR_TORN, flash_log_append(&r1));
    TEST_ASSERT_EQUAL(0, flash_log_init());
    TEST_ASSERT_EQUAL(1, flash_log_info()->valid_records);
}

static void test_sector_recycle(void)
{
    fresh();
    record_t r = mk(0, RECORD_MAX_PAYLOAD);    /* 76-byte frames */
    uint32_t guard = 0;
    while (flash_log_info()->generation == 1 && guard++ < 10000) {
        r.seq = guard;
        TEST_ASSERT_EQUAL(0, flash_log_append(&r));
    }
    TEST_ASSERT_EQUAL(2, flash_log_info()->generation);
    TEST_ASSERT_EQUAL(1, flash_log_info()->erase_count);
    TEST_ASSERT_EQUAL(1, flash_log_info()->recycles);
    TEST_ASSERT_TRUE(flash_log_info()->valid_records < 100);
}

static void test_header_corruption_recycles(void)
{
    fresh();
    record_t r0 = mk(0, 12);
    TEST_ASSERT_EQUAL(0, flash_log_append(&r0));
    memset(s_flash + (LOG_REGION_ADDR - FLASH_BASE), 0x55, 8);  /* garbage header */
    TEST_ASSERT_EQUAL(0, flash_log_init());
    TEST_ASSERT_TRUE(flash_log_info()->recovered_dirty);
    TEST_ASSERT_EQUAL(1, flash_log_info()->generation);
    record_t r1 = mk(1, 12);
    TEST_ASSERT_EQUAL(0, flash_log_append(&r1));
    uint32_t seqs[2] = { 0 };  /* zero-init: analyzer cannot prove drain fills it */
    TEST_ASSERT_EQUAL(1, drain_seqs(seqs, 2));
    TEST_ASSERT_EQUAL(1, seqs[0]);
}

void suite_flash(void)
{
    RUN_TEST(test_program_only_clears_bits);
    RUN_TEST(test_torn_budget_truncates);
    RUN_TEST(test_append_scan_roundtrip);
    RUN_TEST(test_torn_body_record_absent_log_intact);
    RUN_TEST(test_torn_commit_record_absent);
    RUN_TEST(test_sector_recycle);
    RUN_TEST(test_header_corruption_recycles);
}
