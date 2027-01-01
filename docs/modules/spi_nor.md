# Module: drivers/spi_nor — SPI NOR flash (MT25Q command set)

Standard SPI NOR protocol over an abstract bus (stored by value in
the device struct, the M2 lesson): JEDEC ID probe (capacity from the
ID's capacity byte), random read, page program with automatic
splitting at 256-byte page boundaries, 4 KiB subsector erase.
`spi_nor_spi.c` binds the bus to bsp/spi (target builds only); the
host tests bind a fake chip that reproduces NOR rules (AND-program,
in-page wrap on overrun, erase to 0xFF), so a driver that forgets to
split a cross-page write corrupts data and fails its test.

Role in the design: the OTA staging device. Received images land
here first; an internal boot slot is touched only after the staged
image verifies (ota_core). Why staging rather than log storage:
docs/spikes.md S4, docs/tradeoffs.md.

Completion model: program/erase poll the status register's WIP bit
with a generous bound. The Renode model's writes are instantaneous
and its WIP bit is hard-wired to 0 (its write-enable latch is real —
program/erase genuinely require WREN), so in simulation the poll
exits immediately and correctness is proven by read-back; on
hardware the same poll waits for real.
