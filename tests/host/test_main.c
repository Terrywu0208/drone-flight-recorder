/* Host unit-test runner. Each suite registers its tests via RUN_TEST in main. */
#include "unity.h"

void suite_ring_buffer(void);
void suite_crc(void);
void suite_record(void);

void setUp(void) {}
void tearDown(void) {}

int main(void)
{
    UNITY_BEGIN();
    suite_ring_buffer();
    suite_crc();
    suite_record();
    return UNITY_END();
}
