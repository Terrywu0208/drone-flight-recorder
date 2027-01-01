/* spi_nor.c — protocol logic; see spi_nor.h. */
#include "spi_nor.h"

#define CMD_RDID 0x9F
#define CMD_READ 0x03
#define CMD_RDSR 0x05
#define CMD_WREN 0x06
#define CMD_PP   0x02
#define CMD_SE4  0x20

#define SR_WIP 0x01

/* One command frame: CS window around the transfers. */
static int frame(spi_nor_t *dev, const uint8_t *tx1, uint32_t n1,
                 const uint8_t *tx2, uint8_t *rx2, uint32_t n2)
{
    int rc = SPI_NOR_OK;
    dev->bus.cs(dev->bus.ctx, 1);
    if (dev->bus.xfer(dev->bus.ctx, tx1, 0, n1) != 0) rc = SPI_NOR_ERR_BUS;
    if (rc == SPI_NOR_OK && n2 > 0 &&
        dev->bus.xfer(dev->bus.ctx, tx2, rx2, n2) != 0) rc = SPI_NOR_ERR_BUS;
    dev->bus.cs(dev->bus.ctx, 0);
    return rc;
}

static int write_enable(spi_nor_t *dev)
{
    uint8_t cmd = CMD_WREN;
    return frame(dev, &cmd, 1, 0, 0, 0);
}

uint8_t spi_nor_status(spi_nor_t *dev)
{
    uint8_t cmd = CMD_RDSR, sr = 0;
    frame(dev, &cmd, 1, 0, &sr, 1);
    return sr;
}

static int wait_ready(spi_nor_t *dev)
{
    for (uint32_t i = 0; i < 1000000u; i++)
        if (!(spi_nor_status(dev) & SR_WIP)) return SPI_NOR_OK;
    return SPI_NOR_ERR_TIMEOUT;
}

int spi_nor_init(spi_nor_t *dev, const spi_nor_bus_t *bus)
{
    dev->bus = *bus;
    uint8_t cmd = CMD_RDID;
    int rc = frame(dev, &cmd, 1, 0, dev->jedec, 3);
    if (rc != SPI_NOR_OK) return rc;
    if ((dev->jedec[0] == 0x00 && dev->jedec[1] == 0x00 && dev->jedec[2] == 0x00) ||
        (dev->jedec[0] == 0xFF && dev->jedec[1] == 0xFF && dev->jedec[2] == 0xFF))
        return SPI_NOR_ERR_NODEV;
    dev->capacity = 1u << dev->jedec[2];
    return SPI_NOR_OK;
}

int spi_nor_read(spi_nor_t *dev, uint32_t addr, uint8_t *buf, uint32_t len)
{
    if (addr + len > dev->capacity) return SPI_NOR_ERR_PARAM;
    uint8_t hdr[4] = { CMD_READ, (uint8_t)(addr >> 16), (uint8_t)(addr >> 8), (uint8_t)addr };
    return frame(dev, hdr, 4, 0, buf, len);
}

int spi_nor_program(spi_nor_t *dev, uint32_t addr, const uint8_t *data, uint32_t len)
{
    if (addr + len > dev->capacity) return SPI_NOR_ERR_PARAM;
    while (len > 0) {
        uint32_t chunk = SPI_NOR_PAGE_SIZE - (addr % SPI_NOR_PAGE_SIZE);
        if (chunk > len) chunk = len;
        int rc = write_enable(dev);
        if (rc != SPI_NOR_OK) return rc;
        uint8_t hdr[4] = { CMD_PP, (uint8_t)(addr >> 16), (uint8_t)(addr >> 8), (uint8_t)addr };
        rc = frame(dev, hdr, 4, data, 0, chunk);
        if (rc != SPI_NOR_OK) return rc;
        rc = wait_ready(dev);
        if (rc != SPI_NOR_OK) return rc;
        addr += chunk; data += chunk; len -= chunk;
    }
    return SPI_NOR_OK;
}

int spi_nor_erase_subsector(spi_nor_t *dev, uint32_t addr)
{
    if (addr >= dev->capacity) return SPI_NOR_ERR_PARAM;
    int rc = write_enable(dev);
    if (rc != SPI_NOR_OK) return rc;
    uint8_t hdr[4] = { CMD_SE4, (uint8_t)(addr >> 16), (uint8_t)(addr >> 8), (uint8_t)addr };
    rc = frame(dev, hdr, 4, 0, 0, 0);
    if (rc != SPI_NOR_OK) return rc;
    return wait_ready(dev);
}
