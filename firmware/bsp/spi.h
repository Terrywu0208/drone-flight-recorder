/* spi.h — SPI1 master, register level (RM0410). Mode 0, 8-bit frames,
 * software chip select on PA4; PA5/PA6/PA7 = SCK/MISO/MOSI (AF5).
 *
 * Transaction discipline: one command = one CS window (CS low,
 * bytes, CS high), exactly as on hardware. The platform description
 * wires PA4 to the flash model's chip-select input, so the model
 * frames commands on CS edges just like the real chip — see
 * docs/spikes.md, spike S4, for why the wiring is load-bearing
 * (the STM32SPI controller model itself signals no chip select). */
#pragma once
#include <stdint.h>

#define SPI_OK 0
#define SPI_ERR_TIMEOUT (-1)

void spi_init(void);
void spi_cs(int asserted);
/* Full-duplex transfer of len bytes; tx or rx may be NULL (dummy
 * 0xFF bytes are sent / received bytes are discarded). */
int spi_xfer(const uint8_t *tx, uint8_t *rx, uint32_t len);
