/* ota_core: happy path, bad CRC, truncation, overflow — and the
 * N=50 power-cut matrix. Each matrix case arms the torn-write budget
 * to kill one program operation mid-stream, then re-derives the boot
 * decision exactly as the bootloader would (load config, validate
 * target) and asserts the device would boot the OLD image — or, for
 * cuts that land after the config commit point, the complete NEW
 * image. Never a partial one. */
#include "unity.h"
#include "flash_if.h"
#include "boot_config.h"
#include "ota_core.h"
#include "flash_layout.h"
#include "crc.h"
#include <string.h>

static uint8_t s_flash[0x100000];
static uint8_t s_body[4096];

#define BODY_LEN 2048u

static void seed_active_a(void)
{
    flash_if_host_bind(s_flash);
    /* config: gen=1 page on A, active=A */
    boot_config_state_t st;
    boot_config_load(&st);
    boot_config_t c;
    memset(&c, 0, sizeof c);
    c.pending_slot = CONFIG_PENDING_NONE;
    boot_config_save(&st, &c);
    /* slot A: valid image (small body) */
    for (uint32_t i = 0; i < BODY_LEN; i++) s_body[i] = (uint8_t)(i * 7u + 1u);
    image_header_t h;
    memset(&h, 0, sizeof h);
    h.magic = IMAGE_MAGIC; h.version = 0x000100; h.image_length = 512;
    h.image_crc32 = crc32_ieee(s_body, 512);
    memcpy(s_flash + (SLOT_A_ADDR - FLASH_BASE) + IMAGE_HEADER_SIZE, s_body, 512);
    memcpy(s_flash + (SLOT_A_ADDR - FLASH_BASE), &h, sizeof h);
}

static int image_valid(int slot)
{
    uint32_t base = (slot == 0 ? SLOT_A_ADDR : SLOT_B_ADDR) - FLASH_BASE;
    const image_header_t *h = (const image_header_t *)(s_flash + base);
    if (h->magic != IMAGE_MAGIC) return 0;
    if (h->image_length == 0 || h->image_length > IMAGE_MAX_SIZE - IMAGE_HEADER_SIZE) return 0;
    return crc32_ieee(s_flash + base + IMAGE_HEADER_SIZE, h->image_length) == h->image_crc32;
}

/* The bootloader's decision, mirrored: returns the slot that would run. */
static int boot_decision(void)
{
    boot_config_state_t st;
    boot_config_load(&st);
    int target = st.page.pending_slot != CONFIG_PENDING_NONE
                 ? st.page.pending_slot : st.page.active_slot;
    if (image_valid(target)) return target;
    if (image_valid(1 - target)) return 1 - target;
    return -1;   /* brick */
}

static void fill_new_body(void)
{
    for (uint32_t i = 0; i < BODY_LEN; i++) s_body[i] = (uint8_t)(0xA5u ^ (i * 3u));
}

static void test_happy_path(void)
{
    seed_active_a();
    fill_new_body();
    ota_core_t o;
    TEST_ASSERT_EQUAL(OTA_OK, ota_core_begin(&o, BODY_LEN, crc32_ieee(s_body, BODY_LEN), 0x000200, 0));
    TEST_ASSERT_EQUAL(1, o.target_slot);
    TEST_ASSERT_EQUAL(OTA_OK, ota_core_write(&o, s_body, 1000));
    TEST_ASSERT_EQUAL(OTA_OK, ota_core_write(&o, s_body + 1000, BODY_LEN - 1000));
    TEST_ASSERT_EQUAL(OTA_OK, ota_core_finish(&o));
    TEST_ASSERT_TRUE(image_valid(1));
    TEST_ASSERT_EQUAL(1, boot_decision());   /* pending B boots */
    boot_config_state_t st;
    boot_config_load(&st);
    TEST_ASSERT_EQUAL(1, st.page.pending_slot);
}

static void test_bad_crc_never_boots(void)
{
    seed_active_a();
    fill_new_body();
    ota_core_t o;
    TEST_ASSERT_EQUAL(OTA_OK, ota_core_begin(&o, BODY_LEN, 0xDEADBEEF, 0x000200, 0));
    TEST_ASSERT_EQUAL(OTA_OK, ota_core_write(&o, s_body, BODY_LEN));
    TEST_ASSERT_EQUAL(OTA_ERR_CRC, ota_core_finish(&o));
    TEST_ASSERT_FALSE(image_valid(1));       /* header was never written */
    TEST_ASSERT_EQUAL(0, boot_decision());
}

static void test_truncated_and_overflow(void)
{
    seed_active_a();
    fill_new_body();
    ota_core_t o;
    TEST_ASSERT_EQUAL(OTA_OK, ota_core_begin(&o, BODY_LEN, crc32_ieee(s_body, BODY_LEN), 0x000200, 0));
    TEST_ASSERT_EQUAL(OTA_OK, ota_core_write(&o, s_body, 100));
    TEST_ASSERT_EQUAL(OTA_ERR_SIZE, ota_core_finish(&o));
    TEST_ASSERT_EQUAL(OTA_ERR_OVERFLOW, ota_core_write(&o, s_body, BODY_LEN));
    ota_core_abort(&o);
    TEST_ASSERT_EQUAL(0, boot_decision());
}

/* One matrix case: cut the (stage, at_byte) program stream.
 * stage: 0 = body program, 1 = header program, 2 = config program.
 * The budget counts program bytes across the whole OTA session:
 * body bytes come first, then the 32 header bytes, then the config
 * page's 20. We compute the absolute budget that kills byte `at_byte`
 * (0-based) of the chosen stage. */
static void run_cut_case(int stage, uint32_t at_byte, uint32_t chunk)
{
    seed_active_a();
    fill_new_body();
    uint32_t crc = crc32_ieee(s_body, BODY_LEN);
    uint32_t budget;
    if (stage == 0) budget = at_byte;
    else if (stage == 1) budget = BODY_LEN + at_byte;
    else budget = BODY_LEN + 32 + at_byte;
    flash_if_fault_torn_after((int32_t)budget);

    ota_core_t o;
    int rc = ota_core_begin(&o, BODY_LEN, crc, 0x000200, 0);
    if (rc == OTA_OK) {
        uint32_t off = 0;
        while (off < BODY_LEN) {
            uint32_t n = BODY_LEN - off;
            if (n > chunk) n = chunk;
            rc = ota_core_write(&o, s_body + off, n);
            if (rc != OTA_OK) break;
            off += n;
        }
        if (rc == OTA_OK) rc = ota_core_finish(&o);
    }
    flash_if_fault_torn_after(-1);
    /* Whatever stage the cut hit, the boot decision must land on the
     * old image A — the new image may only win complete (no cut in
     * this matrix reaches a committed config pointing at a partial
     * image, because the config program is the LAST write and its own
     * CRC is programmed last within it). */
    TEST_ASSERT_EQUAL(0, boot_decision());
}

static void test_cut_matrix(void)
{
    static const uint32_t chunks[5] = { 1, 7, 64, 256, 2048 };
    int cases = 0;
    for (int ci = 0; ci < 5; ci++) {
        run_cut_case(0, 0, chunks[ci]); cases++;            /* first body byte */
        run_cut_case(0, BODY_LEN / 4, chunks[ci]); cases++; /* 25% */
        run_cut_case(0, BODY_LEN / 2, chunks[ci]); cases++; /* 50% */
        run_cut_case(0, BODY_LEN - 1, chunks[ci]); cases++; /* last body byte */
        run_cut_case(1, 0, chunks[ci]); cases++;            /* first header byte */
        run_cut_case(1, 31, chunks[ci]); cases++;           /* last header byte */
        run_cut_case(2, 0, chunks[ci]); cases++;            /* first config byte */
        run_cut_case(2, 10, chunks[ci]); cases++;           /* config body mid */
        run_cut_case(2, 19, chunks[ci]); cases++;           /* config CRC last byte */
        run_cut_case(0, BODY_LEN * 3 / 4, chunks[ci]); cases++; /* 75% */
    }
    TEST_ASSERT_EQUAL(50, cases);
}

void suite_ota(void)
{
    RUN_TEST(test_happy_path);
    RUN_TEST(test_bad_crc_never_boots);
    RUN_TEST(test_truncated_and_overflow);
    RUN_TEST(test_cut_matrix);
}
