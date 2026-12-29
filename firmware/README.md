# firmware/

C firmware (the product). Layout: `bsp/`, `drivers/bme280/`, `drivers/flash_if/`,
`core/` (ring_buffer, record, flash_log, health), `boot/` (bootloader, ota_agent),
`app/` (FreeRTOS wiring), `linker/` (bootloader / slot A / slot B scripts).
Boundaries: see `docs/architecture.md`. First code lands in M0/M1.
