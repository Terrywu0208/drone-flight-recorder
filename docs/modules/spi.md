# Module: bsp/spi — SPI1 master

Register-level SPI1 master (RM0410): mode 0, 8-bit frames, fPCLK/8,
software chip select on PA4; PA5/6/7 = SCK/MISO/MOSI at AF5.

API: `spi_init()`, `spi_cs(asserted)`, `spi_xfer(tx, rx, len)` —
full-duplex with bounded polls (`SPI_ERR_TIMEOUT` on a stuck flag).

One command = one CS window, exactly as on hardware. The platform
description wires PA4 to the flash model's chip-select input
(`gpioPortA: 4 -> spiFlash@0` in sim/platforms/f7_bme280.repl); that
wiring is load-bearing in simulation because the Renode STM32SPI
host model signals no chip select of its own — the model's command
framing happens on the CS input. Full evidence chain:
docs/spikes.md, spike S4.
