/* spi_nor_spi.c — binds the NOR driver to the BSP SPI1 master.
 * Target builds only (not part of the host test build). */
#include "spi_nor.h"
#include "spi.h"

static int spi_xfer_wrap(void *ctx, const uint8_t *tx, uint8_t *rx, uint32_t len)
{
    (void)ctx;
    return spi_xfer(tx, rx, len);
}

static void spi_cs_wrap(void *ctx, int asserted)
{
    (void)ctx;
    spi_cs(asserted);
}

spi_nor_bus_t spi_nor_bus_spi(void)
{
    spi_nor_bus_t bus = { 0, spi_xfer_wrap, spi_cs_wrap };
    return bus;
}
