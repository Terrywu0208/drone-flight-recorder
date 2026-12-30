/* bme280 — hand-written driver for the Bosch BME280 (datasheet
 * BST-BME280-DS002). Register level, no HAL, no OS headers.
 *
 * The driver talks to an abstract register bus (function pointers), so
 * the exact same code runs on the STM32F7 I2C peripheral in firmware and
 * on a fake register file in host tests.
 *
 * Compensation uses the datasheet integer formulas (section 4.2):
 * temperature in 0.01 degC, pressure in Pa, humidity in %RH x 1024.
 * Pressure and humidity are clamped to the sensor's specified operating
 * range (30000..110000 Pa, 0..100 %RH) — the same clamps Bosch's
 * reference driver applies.
 */
#pragma once
#include <stdint.h>

#define BME280_ADDR7 0x76u
#define BME280_CHIP_ID 0x60u

#define BME280_OK 0
#define BME280_ERR_BUS (-1)
#define BME280_ERR_BAD_ID (-2)

/* Register bus: write_read sends one register byte then reads len bytes
 * (repeated START); both return 0 on success. */
typedef struct {
    int (*write)(void *ctx, uint8_t addr7, const uint8_t *data, uint32_t len);
    int (*write_read)(void *ctx, uint8_t addr7, uint8_t reg, uint8_t *data, uint32_t len);
    void *ctx;
} bme280_bus_t;

/* The I2C-backed bus (firmware). Defined in bme280_i2c.c. */
bme280_bus_t bme280_bus_i2c(void);

typedef struct {
    uint16_t dig_t1;
    int16_t  dig_t2, dig_t3;
    uint16_t dig_p1;
    int16_t  dig_p2, dig_p3, dig_p4, dig_p5, dig_p6, dig_p7, dig_p8, dig_p9;
    uint8_t  dig_h1;
    int16_t  dig_h2;
    uint8_t  dig_h3;
    int16_t  dig_h4, dig_h5;
    int8_t   dig_h6;
} bme280_calib_t;

typedef struct {
    bme280_bus_t bus;   /* stored BY VALUE: the caller may pass a temporary;
                         * retaining its address would dangle (found in M2:
                         * a bus local to main() was clobbered by exception
                         * frames on the main stack after the scheduler started,
                         * and the first in-task read jumped through a garbage
                         * function pointer -> UsageFault INVSTATE). */
    bme280_calib_t calib;
    int32_t t_fine;              /* valid after a temperature compensation */
} bme280_t;

typedef struct {
    int32_t  temp_c_x100;        /* 0.01 degC */
    uint32_t press_pa;           /* Pa */
    uint32_t hum_rh_x1024;       /* %RH x 1024 */
} bme280_reading_t;

/* Probe + load calibration. Verifies the chip ID (0xD0 == 0x60) and reads
 * both calibration blocks (0x88..0xA1, 0xE1..0xF0). */
int bme280_init(bme280_t *dev, const bme280_bus_t *bus);

/* Burst-read the data registers and compensate all three channels. */
/* One raw burst read: uncompensated ADC counts. The application keys
 * sensor-freeze detection on these (see core/health). */
int bme280_read_raw(bme280_t *dev, uint32_t *adc_p, uint32_t *adc_t, uint32_t *adc_h);

int bme280_read(bme280_t *dev, bme280_reading_t *out);

/* Pure compensation, exposed for host tests: unpack is separate so tests
 * can drive raw ADC values directly. */
void bme280_compensate(const bme280_calib_t *calib, uint32_t adc_p,
                       uint32_t adc_t, uint32_t adc_h, bme280_reading_t *out);
