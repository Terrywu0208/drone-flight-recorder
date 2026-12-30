/* BME280 driver tests: a fake register bus serves the datasheet-example
 * calibration and chosen raw ADC values; the driver's compensated outputs
 * must match the reference vectors in tests/data/bme280_vectors.csv
 * (generated with Bosch's official driver as oracle — see that README).
 * Tolerances per the data README: T and H exact, P within 10 Pa. */
#include "unity.h"
#include "bme280.h"
#include <string.h>

static uint8_t fake_regs[256];
static int fake_bus_error;
static int fake_fail_from_call;   /* >0: write_read calls from this one on fail */
static int fake_call_count;

static int fake_write(void *ctx, uint8_t addr, const uint8_t *data, uint32_t len)
{
    (void)ctx; (void)addr; (void)data; (void)len;
    return fake_bus_error ? -1 : 0;
}
static int fake_write_read(void *ctx, uint8_t addr, uint8_t reg, uint8_t *data, uint32_t len)
{
    (void)ctx; (void)addr;
    if (fake_bus_error) return -1;
    fake_call_count++;
    if (fake_fail_from_call > 0 && fake_call_count >= fake_fail_from_call) return -1;
    memcpy(data, fake_regs + reg, len);
    return 0;
}
static bme280_bus_t fake_bus = { .write = fake_write, .write_read = fake_write_read, .ctx = 0 };

static void put_u16(uint8_t at, uint16_t v) { fake_regs[at] = v & 0xFF; fake_regs[at + 1] = v >> 8; }
static void put_s16(uint8_t at, int16_t v) { put_u16(at, (uint16_t)v); }

static void load_fake_calib(void)
{
    memset(fake_regs, 0, sizeof fake_regs);
    fake_regs[0xD0] = 0x60;
    put_u16(0x88, 27504); put_s16(0x8A, 26435); put_s16(0x8C, -1000);
    put_u16(0x8E, 36477); put_s16(0x90, -10685); put_s16(0x92, 3024);
    put_s16(0x94, 2855);  put_s16(0x96, 140);   put_s16(0x98, -7);
    put_s16(0x9A, 15500); put_s16(0x9C, -14600); put_s16(0x9E, 6000);
    fake_regs[0xA1] = 75;
    put_s16(0xE1, 361); fake_regs[0xE3] = 0;
    fake_regs[0xE4] = (308 >> 4) & 0xFF;
    fake_regs[0xE5] = (308 & 0xF);
    fake_regs[0xE6] = 0;
    fake_regs[0xE7] = 30;
    fake_bus_error = 0;
    fake_fail_from_call = 0;
    fake_call_count = 0;
}

static void load_fake_raw(uint32_t adc_p, uint32_t adc_t, uint32_t adc_h)
{
    fake_regs[0xF7] = (adc_p >> 12) & 0xFF;
    fake_regs[0xF8] = (adc_p >> 4) & 0xFF;
    fake_regs[0xF9] = (adc_p << 4) & 0xFF;
    fake_regs[0xFA] = (adc_t >> 12) & 0xFF;
    fake_regs[0xFB] = (adc_t >> 4) & 0xFF;
    fake_regs[0xFC] = (adc_t << 4) & 0xFF;
    fake_regs[0xFD] = (adc_h >> 8) & 0xFF;
    fake_regs[0xFE] = adc_h & 0xFF;
}

/* adc_p, adc_t, adc_h, temp_c_x100, press_pa, hum_rh_x1024 — from the CSV */
static const struct { uint32_t p, t, h; int32_t temp; uint32_t press, hum; } vectors[] = {
    {415148, 529376, 31234,  2805, 101111,  66307},
    {380000, 500000, 25000,  1885, 105706,  29963},
    {450000, 560000, 40000,  3763,  96457, 102400},
    {300000, 400000, 10000, -1263, 110000,      0},
    {415148, 529376,     0,  2805, 101111,      0},
    {330000, 480000, 20753,  1257, 110000,   5840},
};

static void test_compensation_vectors(void)
{
    load_fake_calib();
    bme280_t dev;
    TEST_ASSERT_EQUAL_INT(BME280_OK, bme280_init(&dev, &fake_bus));
    /* calibration parsing spot-checks, incl. the shared-byte H4/H5 packing */
    TEST_ASSERT_EQUAL_UINT16(27504, dev.calib.dig_t1);
    TEST_ASSERT_EQUAL_INT16(-1000, dev.calib.dig_t3);
    TEST_ASSERT_EQUAL_INT16(308, dev.calib.dig_h4);
    TEST_ASSERT_EQUAL_INT16(0, dev.calib.dig_h5);
    for (unsigned i = 0; i < sizeof vectors / sizeof vectors[0]; i++) {
        load_fake_raw(vectors[i].p, vectors[i].t, vectors[i].h);
        bme280_reading_t r;
        TEST_ASSERT_EQUAL_INT(BME280_OK, bme280_read(&dev, &r));
        TEST_ASSERT_EQUAL_INT32(vectors[i].temp, r.temp_c_x100);
        TEST_ASSERT_UINT_WITHIN(10, vectors[i].press, r.press_pa);
        TEST_ASSERT_EQUAL_UINT32(vectors[i].hum, r.hum_rh_x1024);
    }
}

/* A bus that dies halfway through init (here: from the second
 * calibration-block read on) must fail init cleanly — no
 * half-initialised device that later produces plausible garbage. */
static void test_partial_calib_read_fails_cleanly(void)
{
    load_fake_calib();
    fake_fail_from_call = 3;   /* chip-id ok, block 1 ok, block 2 dies */
    bme280_t dev;
    TEST_ASSERT_NOT_EQUAL(0, bme280_init(&dev, &fake_bus));
    fake_fail_from_call = 0;
    fake_call_count = 0;
    TEST_ASSERT_EQUAL(0, bme280_init(&dev, &fake_bus));
}

static void test_bus_error_propagates(void)
{
    load_fake_calib();
    fake_bus_error = 1;
    bme280_t dev;
    TEST_ASSERT_EQUAL_INT(BME280_ERR_BUS, bme280_init(&dev, &fake_bus));
}

static void test_bad_chip_id_rejected(void)
{
    load_fake_calib();
    fake_regs[0xD0] = 0x58; /* that is a BMP280, not a BME280 */
    bme280_t dev;
    TEST_ASSERT_EQUAL_INT(BME280_ERR_BAD_ID, bme280_init(&dev, &fake_bus));
}

void suite_bme280(void)
{
    RUN_TEST(test_compensation_vectors);
    RUN_TEST(test_bus_error_propagates);
    RUN_TEST(test_partial_calib_read_fails_cleanly);
    RUN_TEST(test_bad_chip_id_rejected);
}
