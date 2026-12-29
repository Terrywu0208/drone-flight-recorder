/* bme280 — hand-written driver for the Bosch BME280 (datasheet BST-BME280-DS002).
 * Register level over the bsp I2C layer; no HAL, no OS headers.
 *
 * Status: probe + raw reads implemented. Calibration parsing and the
 * datasheet compensation formulas are M1 scope (TODO below) — the raw data
 * path is complete so the pipeline and tests can run on real register values.
 */
#pragma once
#include <stdint.h>

#define BME280_ADDR7 0x76u
#define BME280_CHIP_ID 0x60u

#define BME280_OK 0
#define BME280_ERR_BUS (-1)
#define BME280_ERR_BAD_ID (-2)

/* Probe the sensor: reads chip ID register 0xD0.
 * Returns BME280_OK and stores the ID when the sensor answers. */
int bme280_probe(uint8_t *chip_id_out);

/* Burst-read the 8 raw data registers 0xF7..0xFE (press[3] temp[3] hum[2],
 * datasheet register order). */
int bme280_read_raw(uint8_t raw[8]);

/* TODO(M1): calibration readout (0x88..0xA1, 0xE1..0xF0) and compensated
 * temperature / pressure / humidity per datasheet section 4.2. */
