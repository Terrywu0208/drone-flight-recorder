#include "bme280.h"

#define REG_CHIP_ID 0xD0u
#define REG_CALIB1  0x88u   /* 26 bytes: T1..P9 + H1 */
#define REG_CALIB2  0xE1u   /* 7 bytes: H2..H6 */
#define REG_DATA    0xF7u   /* 8 bytes: press, temp, hum */

/* ---- little-endian helpers (calibration is stored LE on the sensor) ---- */
static uint16_t get_u16(const uint8_t *p) { return (uint16_t)p[0] | ((uint16_t)p[1] << 8); }
static int16_t  get_s16(const uint8_t *p) { return (int16_t)get_u16(p); }

int bme280_init(bme280_t *dev, const bme280_bus_t *bus)
{
    dev->bus = *bus;
    uint8_t id = 0;
    if (bus->write_read(bus->ctx, BME280_ADDR7, REG_CHIP_ID, &id, 1) != 0)
        return BME280_ERR_BUS;
    if (id != BME280_CHIP_ID)
        return BME280_ERR_BAD_ID;

    uint8_t c1[26];
    if (bus->write_read(bus->ctx, BME280_ADDR7, REG_CALIB1, c1, sizeof c1) != 0)
        return BME280_ERR_BUS;
    bme280_calib_t *k = &dev->calib;
    k->dig_t1 = get_u16(c1 + 0);
    k->dig_t2 = get_s16(c1 + 2);
    k->dig_t3 = get_s16(c1 + 4);
    k->dig_p1 = get_u16(c1 + 6);
    k->dig_p2 = get_s16(c1 + 8);
    k->dig_p3 = get_s16(c1 + 10);
    k->dig_p4 = get_s16(c1 + 12);
    k->dig_p5 = get_s16(c1 + 14);
    k->dig_p6 = get_s16(c1 + 16);
    k->dig_p7 = get_s16(c1 + 18);
    k->dig_p8 = get_s16(c1 + 20);
    k->dig_p9 = get_s16(c1 + 22);
    k->dig_h1 = c1[25];              /* 0xA1 */

    uint8_t c2[7];
    if (bus->write_read(bus->ctx, BME280_ADDR7, REG_CALIB2, c2, sizeof c2) != 0)
        return BME280_ERR_BUS;
    k->dig_h2 = get_s16(c2 + 0);
    k->dig_h3 = c2[2];
    /* H4/H5 are 12-bit values sharing byte 0xE5 (datasheet table 16). */
    k->dig_h4 = (int16_t)(((uint16_t)c2[3] << 4) | (c2[4] & 0x0F));
    if (k->dig_h4 & 0x800) k->dig_h4 = (int16_t)(k->dig_h4 - 0x1000);
    k->dig_h5 = (int16_t)(((uint16_t)c2[5] << 4) | (c2[4] >> 4));
    if (k->dig_h5 & 0x800) k->dig_h5 = (int16_t)(k->dig_h5 - 0x1000);
    k->dig_h6 = (int8_t)c2[6];
    dev->t_fine = 0;
    return BME280_OK;
}

/* ---- compensation (datasheet section 4.2 integer formulas) ----
 * Written in the division form Bosch's reference driver uses: C integer
 * division truncates toward zero, while the datasheet's shift notation
 * floors — for negative intermediates (sub-zero temperatures) the two
 * differ by 1 LSB, and the reference behaviour is the division form.
 * Outputs are clamped to the sensor's specified ranges, as in the
 * reference driver: -40..+85 degC, 30000..110000 Pa, 0..100 %RH. */

static int32_t compensate_temp(const bme280_calib_t *k, uint32_t adc_t, int32_t *t_fine_out)
{
    int32_t var1 = (int32_t)((adc_t / 8) - ((int32_t)k->dig_t1 * 2));
    var1 = (var1 * (int32_t)k->dig_t2) / 2048;
    int32_t var2 = (int32_t)((adc_t / 16) - (int32_t)k->dig_t1);
    var2 = (((var2 * var2) / 4096) * (int32_t)k->dig_t3) / 16384;
    int32_t t_fine = var1 + var2;
    if (t_fine_out) *t_fine_out = t_fine;
    int32_t temperature = (t_fine * 5 + 128) / 256;
    if (temperature < -4000) temperature = -4000;
    if (temperature > 8500) temperature = 8500;
    return temperature;
}

static uint32_t compensate_press(const bme280_calib_t *k, int32_t t_fine, uint32_t adc_p)
{
    int64_t var1 = (int64_t)t_fine - 128000;
    int64_t var2 = var1 * var1 * (int64_t)k->dig_p6
                   + ((var1 * (int64_t)k->dig_p5) * 131072)
                   + ((int64_t)k->dig_p4 * INT64_C(34359738368));
    var1 = ((var1 * var1 * (int64_t)k->dig_p3) / 256)
           + ((var1 * (int64_t)k->dig_p2) * 4096);
    var1 = (INT64_C(140737488355328) + var1) * (int64_t)k->dig_p1 / INT64_C(8589934592);
    if (var1 == 0) return 30000u;                  /* divide-by-zero guard: report range floor */
    int64_t var4 = 1048576 - (int64_t)adc_p;
    var4 = (((var4 * INT64_C(2147483648)) - var2) * 3125) / var1;
    var1 = ((int64_t)k->dig_p9 * (var4 / 8192) * (var4 / 8192)) / 33554432;
    var2 = ((int64_t)k->dig_p8 * var4) / 524288;
    var4 = ((var4 + var1 + var2) / 256) + ((int64_t)k->dig_p7 * 16);
    uint32_t press_x100 = (uint32_t)(((var4 / 2) * 100) / 128);
    if (press_x100 < 3000000u) press_x100 = 3000000u;
    if (press_x100 > 11000000u) press_x100 = 11000000u;
    return (press_x100 + 50) / 100;                /* whole Pa, rounded */
}

static uint32_t compensate_hum(const bme280_calib_t *k, int32_t t_fine, uint32_t adc_h)
{
    int32_t var1 = t_fine - 76800;
    int32_t var5 = (((int32_t)(adc_h * 16384) - ((int32_t)k->dig_h4 * 1048576)
                     - ((int32_t)k->dig_h5 * var1)) + 16384) / 32768;
    int32_t var2 = (var1 * (int32_t)k->dig_h6) / 1024;
    int32_t var3 = (var1 * (int32_t)k->dig_h3) / 2048;
    int32_t var4 = ((var2 * (var3 + 32768)) / 1024) + 2097152;
    var2 = ((var4 * (int32_t)k->dig_h2) + 8192) / 16384;
    var3 = var5 * var2;
    var4 = ((var3 / 32768) * (var3 / 32768)) / 128;
    var5 = var3 - ((var4 * (int32_t)k->dig_h1) / 16);
    if (var5 < 0) var5 = 0;
    if (var5 > 419430400) var5 = 419430400;
    uint32_t hum = (uint32_t)(var5 / 4096);        /* %RH x 1024 */
    if (hum > 102400u) hum = 102400u;
    return hum;
}

void bme280_compensate(const bme280_calib_t *calib, uint32_t adc_p,
                       uint32_t adc_t, uint32_t adc_h, bme280_reading_t *out)
{
    int32_t t_fine = 0;
    out->temp_c_x100 = compensate_temp(calib, adc_t, &t_fine);
    out->press_pa = compensate_press(calib, t_fine, adc_p);
    out->hum_rh_x1024 = compensate_hum(calib, t_fine, adc_h);
}

int bme280_read_raw(bme280_t *dev, uint32_t *adc_p, uint32_t *adc_t, uint32_t *adc_h)
{
    uint8_t raw[8];
    if (dev->bus.write_read(dev->bus.ctx, BME280_ADDR7, REG_DATA, raw, sizeof raw) != 0)
        return BME280_ERR_BUS;
    *adc_p = ((uint32_t)raw[0] << 12) | ((uint32_t)raw[1] << 4) | (raw[2] >> 4);
    *adc_t = ((uint32_t)raw[3] << 12) | ((uint32_t)raw[4] << 4) | (raw[5] >> 4);
    *adc_h = ((uint32_t)raw[6] << 8) | raw[7];
    return BME280_OK;
}

int bme280_read(bme280_t *dev, bme280_reading_t *out)
{
    uint32_t adc_p, adc_t, adc_h;
    if (bme280_read_raw(dev, &adc_p, &adc_t, &adc_h) != BME280_OK)
        return BME280_ERR_BUS;
    int32_t t_fine = 0;
    out->temp_c_x100 = compensate_temp(&dev->calib, adc_t, &t_fine);
    dev->t_fine = t_fine;
    out->press_pa = compensate_press(&dev->calib, t_fine, adc_p);
    out->hum_rh_x1024 = compensate_hum(&dev->calib, t_fine, adc_h);
    return BME280_OK;
}
