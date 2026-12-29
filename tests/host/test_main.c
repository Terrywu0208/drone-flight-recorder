/* Host unit-test runner. Each suite registers its tests via RUN_TEST in main. */
#include "unity.h"

void suite_ring_buffer(void);
void suite_crc(void);
void suite_record(void);
void suite_bme280(void);

void setUp(void) {}
void tearDown(void) {}

int main(void)
{
    UNITY_BEGIN();
    suite_ring_buffer();
    suite_crc();
    suite_record();
    suite_bme280();
    return UNITY_END();
}
