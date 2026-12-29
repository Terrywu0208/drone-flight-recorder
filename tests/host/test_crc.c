#include "unity.h"
#include "crc.h"
#include <string.h>

static void test_crc16_ccitt_check_value(void)
{
    /* standard check value: CRC-16/CCITT-FALSE of "123456789" is 0x29B1 */
    const uint8_t s[] = "123456789";
    TEST_ASSERT_EQUAL_HEX16(0x29B1, crc16_ccitt(s, 9));
}

static void test_crc32_check_value(void)
{
    /* standard check value: CRC-32 of "123456789" is 0xCBF43926 */
    const uint8_t s[] = "123456789";
    TEST_ASSERT_EQUAL_HEX32(0xCBF43926u, crc32_ieee(s, 9));
}

static void test_crc_empty(void)
{
    const uint8_t s[] = "";
    TEST_ASSERT_EQUAL_HEX16(0xFFFF, crc16_ccitt(s, 0));
    TEST_ASSERT_EQUAL_HEX32(0x00000000u, crc32_ieee(s, 0));
}

void suite_crc(void)
{
    RUN_TEST(test_crc16_ccitt_check_value);
    RUN_TEST(test_crc32_check_value);
    RUN_TEST(test_crc_empty);
}
