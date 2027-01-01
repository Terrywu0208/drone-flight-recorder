/* spi_nor.h — SPI NOR flash driver (Micron MT25Q command set, the
 * de-facto standard SPI NOR protocol): JEDEC ID probe, random read,
 * page program (256-byte pages, split at page boundaries), 4 KiB
 * subsector erase. Written against an abstract bus so the protocol
 * logic is host-testable; spi_nor_spi.c binds it to the BSP SPI1.
 *
 * Completion model: program/erase completion is polled on the status
 * register's write-in-progress bit with a generous bound. The Renode
 * MT25Q model executes writes instantaneously and always reports
 * not-busy (its WEL bit is real, its WIP bit is hard-wired to 0 —
 * spike S4), so in simulation the poll exits immediately and
 * correctness is proven by read-back; on hardware the same poll
 * waits for real. */
#pragma once
#include <stdint.h>

#define SPI_NOR_OK 0
#define SPI_NOR_ERR_BUS (-1)
#define SPI_NOR_ERR_NODEV (-2)
#define SPI_NOR_ERR_PARAM (-3)
#define SPI_NOR_ERR_TIMEOUT (-4)

#define SPI_NOR_PAGE_SIZE 256u
#define SPI_NOR_SUBSECTOR_SIZE 4096u

typedef struct {
    void *ctx;
    int (*xfer)(void *ctx, const uint8_t *tx, uint8_t *rx, uint32_t len);
    void (*cs)(void *ctx, int asserted);
} spi_nor_bus_t;

typedef struct {
    spi_nor_bus_t bus;          /* stored by value (see bme280.h note) */
    uint8_t jedec[3];
    uint32_t capacity;          /* bytes, from the JEDEC capacity byte */
} spi_nor_t;

/* Probe: reads the JEDEC ID; fails on an all-0x00/all-0xFF bus. */
int spi_nor_init(spi_nor_t *dev, const spi_nor_bus_t *bus);
int spi_nor_read(spi_nor_t *dev, uint32_t addr, uint8_t *buf, uint32_t len);
int spi_nor_program(spi_nor_t *dev, uint32_t addr, const uint8_t *data, uint32_t len);
int spi_nor_erase_subsector(spi_nor_t *dev, uint32_t addr);
uint8_t spi_nor_status(spi_nor_t *dev);

/* BSP binding (spi_nor_spi.c, target builds only). */
spi_nor_bus_t spi_nor_bus_spi(void);
