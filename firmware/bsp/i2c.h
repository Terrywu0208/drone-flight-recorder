/* i2c — polled STM32F7 I2C1 master (PB6/PB7 AF4), register level, no HAL.
 * The bus layer the BME280 driver sits on. Timeouts are bounded polls;
 * a timeout or NACK returns an error code, never a hang. */
#pragma once
#include <stdint.h>

#define I2C_OK 0
#define I2C_ERR_TIMEOUT (-1)
#define I2C_ERR_NACK (-2)

void i2c_init(void);
/* Cumulative count of failed transactions (timeout or NACK). The
 * health layer turns consecutive failures into sensor_no_data; this
 * counter is the audit trail. */
uint32_t i2c_error_count(void);
/* Bus recovery after a timeout: 9 SCL pulses with SDA released, then
 * a STOP, then peripheral re-init. For a slave stuck mid-byte holding
 * SDA low. Called automatically on I2C_ERR_TIMEOUT; the failed
 * transaction itself is NOT retried (retry policy is the caller's). */
void i2c_bus_recover(void);
/* Write len bytes to 7-bit address addr7, then STOP. */
int i2c_write(uint8_t addr7, const uint8_t *data, uint32_t len);
/* Combined transaction: write 1 register byte, repeated START, read len
 * bytes, STOP. The BME280 register-read shape. */
int i2c_write_read(uint8_t addr7, uint8_t reg, uint8_t *data, uint32_t len);
