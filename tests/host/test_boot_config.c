/* boot_config ping-pong store: generation arbitration, CRC fallback,
 * torn saves at both program phases. */
#include "unity.h"
#include "flash_if.h"
#include "boot_config.h"
#include "flash_layout.h"
#include <string.h>

static uint8_t s_flash[0x100000];

static boot_config_t mk(uint8_t active, uint8_t pending, uint8_t boot_count, uint8_t flags)
{
    boot_config_t c;
    memset(&c, 0, sizeof c);
    c.active_slot = active;
    c.pending_slot = pending;
    c.boot_count = boot_count;
    c.flags = flags;
    return c;
}

static void test_fresh_defaults(void)
{
    flash_if_host_bind(s_flash);
    boot_config_state_t st;
    TEST_ASSERT_EQUAL(0, boot_config_load(&st));
    TEST_ASSERT_EQUAL(-1, st.source);
    TEST_ASSERT_EQUAL(0, st.generation);
    TEST_ASSERT_EQUAL(0, st.page.active_slot);
    TEST_ASSERT_EQUAL(CONFIG_PENDING_NONE, st.page.pending_slot);
}

static void test_ping_pong_generations(void)
{
    flash_if_host_bind(s_flash);
    boot_config_state_t st;
    boot_config_load(&st);
    boot_config_t c1 = mk(0, CONFIG_PENDING_NONE, 0, 0);
    TEST_ASSERT_EQUAL(0, boot_config_save(&st, &c1));
    TEST_ASSERT_EQUAL(0, st.source);            /* first save lands on A */
    TEST_ASSERT_EQUAL(1, st.generation);
    boot_config_t c2 = mk(1, CONFIG_PENDING_NONE, 0, 0);
    TEST_ASSERT_EQUAL(0, boot_config_save(&st, &c2));
    TEST_ASSERT_EQUAL(1, st.source);            /* second save flips to B */
    TEST_ASSERT_EQUAL(2, st.generation);
    boot_config_state_t re;
    TEST_ASSERT_EQUAL(0, boot_config_load(&re));
    TEST_ASSERT_EQUAL(1, re.source);
    TEST_ASSERT_EQUAL(1, re.page.active_slot);
}

static void test_crc_fallback_to_older_page(void)
{
    flash_if_host_bind(s_flash);
    boot_config_state_t st;
    boot_config_load(&st);
    boot_config_t c1 = mk(0, CONFIG_PENDING_NONE, 0, 0);
    boot_config_save(&st, &c1);
    boot_config_t c2 = mk(1, CONFIG_PENDING_NONE, 0, 0);
    boot_config_save(&st, &c2);
    /* damage the newer page (B) body so its CRC fails */
    s_flash[(CONFIG_B_ADDR - FLASH_BASE) + 8] ^= 0x01;
    boot_config_state_t re;
    TEST_ASSERT_EQUAL(0, boot_config_load(&re));
    TEST_ASSERT_EQUAL(0, re.source);
    TEST_ASSERT_EQUAL(1, re.generation);
    TEST_ASSERT_EQUAL(0, re.page.active_slot);
}

static void test_torn_save_keeps_previous_winner(void)
{
    flash_if_host_bind(s_flash);
    boot_config_state_t st;
    boot_config_load(&st);
    boot_config_t c1 = mk(0, CONFIG_PENDING_NONE, 0, 0);
    TEST_ASSERT_EQUAL(0, boot_config_save(&st, &c1));

    boot_config_t c2 = mk(1, CONFIG_PENDING_NONE, 0, 0);
    flash_if_fault_torn_after(8);               /* dies mid-body */
    TEST_ASSERT_EQUAL(FLASH_ERR_TORN, boot_config_save(&st, &c2));
    boot_config_state_t re;
    boot_config_load(&re);
    TEST_ASSERT_EQUAL(1, re.generation);
    TEST_ASSERT_EQUAL(0, re.page.active_slot);

    flash_if_fault_torn_after(18);              /* dies inside the CRC word */
    TEST_ASSERT_EQUAL(FLASH_ERR_TORN, boot_config_save(&st, &c2));
    boot_config_load(&re);
    TEST_ASSERT_EQUAL(1, re.generation);

    TEST_ASSERT_EQUAL(0, boot_config_save(&st, &c2));   /* clean retry works */
    boot_config_load(&re);
    TEST_ASSERT_EQUAL(2, re.generation);
    TEST_ASSERT_EQUAL(1, re.page.active_slot);
}

static void test_boot_count_flow_persists(void)
{
    flash_if_host_bind(s_flash);
    boot_config_state_t st;
    boot_config_load(&st);
    boot_config_t c = mk(0, 1, 0, 0);           /* pending = B */
    TEST_ASSERT_EQUAL(0, boot_config_save(&st, &c));
    for (uint8_t k = 1; k <= 3; k++) {          /* three boot attempts */
        boot_config_state_t cur;
        boot_config_load(&cur);
        boot_config_t n = cur.page;
        n.boot_count = k;
        TEST_ASSERT_EQUAL(0, boot_config_save(&cur, &n));
    }
    boot_config_state_t re;
    boot_config_load(&re);
    TEST_ASSERT_EQUAL(3, re.page.boot_count);
    TEST_ASSERT_EQUAL(1, re.page.pending_slot);
    TEST_ASSERT_EQUAL(4, re.generation);
}

void suite_boot_config(void)
{
    RUN_TEST(test_fresh_defaults);
    RUN_TEST(test_ping_pong_generations);
    RUN_TEST(test_crc_fallback_to_older_page);
    RUN_TEST(test_torn_save_keeps_previous_winner);
    RUN_TEST(test_boot_count_flow_persists);
}
