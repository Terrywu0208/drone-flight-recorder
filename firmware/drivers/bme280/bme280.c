#include "bme280.h"
#include "i2c.h"

int bme280_probe(uint8_t *chip_id_out)
{
    uint8_t id = 0;
    if (i2c_write_read(BME280_ADDR7, 0xD0, &id, 1) != I2C_OK)
        return BME280_ERR_BUS;
    if (chip_id_out) *chip_id_out = id;
    return id == BME280_CHIP_ID ? BME280_OK : BME280_ERR_BAD_ID;
}

int bme280_read_raw(uint8_t raw[8])
{
    return i2c_write_read(BME280_ADDR7, 0xF7, raw, 8) == I2C_OK
               ? BME280_OK
               : BME280_ERR_BUS;
}
