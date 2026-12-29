/* Oracle: run Bosch's official BME280 driver end-to-end over a fake
 * register bus, so the compensation outputs are Bosch's own arithmetic —
 * the reference Terry's hand-written driver is tested against in M1. */
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include "bme280.h"

static uint8_t regs[256];

static BME280_INTF_RET_TYPE fake_read(uint8_t reg, uint8_t *data, uint32_t len, void *intf)
{
    (void)intf;
    memcpy(data, regs + reg, len);
    return BME280_OK;
}
static BME280_INTF_RET_TYPE fake_write(uint8_t reg, const uint8_t *data, uint32_t len, void *intf)
{
    (void)intf;
    memcpy(regs + reg, data, len);
    return BME280_OK;
}
static void fake_delay(uint32_t us, void *intf) { (void)us; (void)intf; }

static void put_u16(uint8_t at, uint16_t v) { regs[at] = v & 0xFF; regs[at + 1] = v >> 8; }
static void put_s16(uint8_t at, int16_t v) { put_u16(at, (uint16_t)v); }

static void load_calib(void)
{
    put_u16(0x88, 27504);            /* dig_T1 */
    put_s16(0x8A, 26435);            /* dig_T2 */
    put_s16(0x8C, -1000);            /* dig_T3 */
    put_u16(0x8E, 36477);            /* dig_P1 */
    put_s16(0x90, -10685);           /* dig_P2 */
    put_s16(0x92, 3024);             /* dig_P3 */
    put_s16(0x94, 2855);             /* dig_P4 */
    put_s16(0x96, 140);              /* dig_P5 */
    put_s16(0x98, -7);               /* dig_P6 */
    put_s16(0x9A, 15500);            /* dig_P7 */
    put_s16(0x9C, -14600);           /* dig_P8 */
    put_s16(0x9E, 6000);             /* dig_P9 */
    regs[0xA1] = 75;                 /* dig_H1 */
    put_s16(0xE1, 361);              /* dig_H2 */
    regs[0xE3] = 0;                  /* dig_H3 */
    regs[0xE4] = (308 >> 4) & 0xFF;  /* dig_H4 = 308 */
    regs[0xE5] = (308 & 0xF) | ((0 & 0xF) << 4); /* H4 low nibble | H5 low nibble (dig_H5 = 0) */
    regs[0xE6] = 0;                  /* dig_H5 high byte */
    regs[0xE7] = 30;                 /* dig_H6 */
}

static void load_raw(uint32_t adc_p, uint32_t adc_t, uint32_t adc_h)
{
    regs[0xF7] = (adc_p >> 12) & 0xFF;
    regs[0xF8] = (adc_p >> 4) & 0xFF;
    regs[0xF9] = (adc_p << 4) & 0xFF;
    regs[0xFA] = (adc_t >> 12) & 0xFF;
    regs[0xFB] = (adc_t >> 4) & 0xFF;
    regs[0xFC] = (adc_t << 4) & 0xFF;
    regs[0xFD] = (adc_h >> 8) & 0xFF;
    regs[0xFE] = adc_h & 0xFF;
}

int main(void)
{
    static const struct { uint32_t p, t, h; } vec[] = {
        {415148, 529376, 31234},
        {380000, 500000, 25000},
        {450000, 560000, 40000},
        {300000, 400000, 10000},
        {415148, 529376, 0},
        {330000, 480000, 20753},
    };
    memset(regs, 0, sizeof regs);
    regs[0xD0] = 0x60;
    load_calib();

    struct bme280_dev dev;
    dev.read = fake_read;
    dev.write = fake_write;
    dev.delay_us = fake_delay;
    dev.intf = BME280_I2C_INTF;
    int8_t rslt = bme280_init(&dev);
    if (rslt != BME280_OK) { fprintf(stderr, "init failed: %d\n", rslt); return 1; }

    printf("adc_p,adc_t,adc_h,temp_c_x100,press_pa,hum_rh_x1024\n");
    for (unsigned i = 0; i < sizeof vec / sizeof vec[0]; i++) {
        load_raw(vec[i].p, vec[i].t, vec[i].h);
        struct bme280_data data;
        rslt = bme280_get_sensor_data(BME280_ALL, &data, &dev);
        if (rslt != BME280_OK) { fprintf(stderr, "read failed: %d\n", rslt); return 1; }
        printf("%u,%u,%u,%ld,%lu,%lu\n", vec[i].p, vec[i].t, vec[i].h,
               (long)data.temperature, (unsigned long)data.pressure,
               (unsigned long)data.humidity);
    }
    return 0;
}
