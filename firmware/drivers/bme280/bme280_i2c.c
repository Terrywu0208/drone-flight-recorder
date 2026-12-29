/* bme280_i2c — the firmware instance of the BME280 bus, backed by the
 * polled STM32F7 I2C1 master in bsp/i2c. */
#include "bme280.h"
#include "i2c.h"

static int i2c_write_fn(void *ctx, uint8_t addr7, const uint8_t *data, uint32_t len)
{
    (void)ctx;
    return i2c_write(addr7, data, len);
}
static int i2c_write_read_fn(void *ctx, uint8_t addr7, uint8_t reg, uint8_t *data, uint32_t len)
{
    (void)ctx;
    return i2c_write_read(addr7, reg, data, len);
}

bme280_bus_t bme280_bus_i2c(void)
{
    bme280_bus_t bus = { .write = i2c_write_fn, .write_read = i2c_write_read_fn, .ctx = 0 };
    return bus;
}
