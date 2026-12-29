# bsp — board support (simulated STM32F746)

Responsibility: everything that touches a hardware register outside a
driver: USART2 console, the I2C1 bus master, startup/vector table, minimal
string functions. Register definitions live in `bsp/stm32f746.h` (RM0410).
Public interface: `console.h` (UART + contract marker helper), `i2c.h`
(polled write / write-read with bounded timeouts — errors are return codes,
never hangs). Invariant: no module above bsp includes register headers.
