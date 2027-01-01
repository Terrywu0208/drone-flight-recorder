/* Host unit-test runner. Each suite registers its tests via RUN_TEST in main. */
#include "unity.h"

void suite_ring_buffer(void);
void suite_crc(void);
void suite_record(void);
void suite_bme280(void);
void suite_health_jitter(void);
void suite_flash(void);
void suite_boot_config(void);
void suite_ota(void);
void suite_spi_nor(void);
void suite_sha256(void);

void setUp(void) {}
void tearDown(void) {}

int main(void)
{
    UNITY_BEGIN();
    suite_ring_buffer();
    suite_crc();
    suite_record();
    suite_bme280();
    suite_health_jitter();
    suite_flash();
    suite_boot_config();
    suite_ota();
    suite_spi_nor();
    suite_sha256();
    return UNITY_END();
}
