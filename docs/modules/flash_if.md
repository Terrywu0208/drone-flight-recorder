# Module: drivers/flash_if

- **Responsibility**: the flash device boundary. One API with NOR
  semantics enforced: erased = 0xFF, program only clears bits (AND),
  erase per sector (F746 map). In simulation the F746 flash is plain
  memory, so the backend applies these rules in software over the
  memory-mapped region; on the host the identical code runs against a
  bound RAM array. A register-level F7 backend (FLASH->KEYR/CR) is
  future hardware work behind this interface.
- **Interface**: `flash_if_read/program/erase_range`,
  `flash_if_sector_erase_count`, and the fault-injection arm
  `flash_if_fault_torn_after(budget)` — a byte budget after which the
  in-flight program stops and returns FLASH_ERR_TORN, modelling a
  power cut mid-write. Injection only fires when a test arms it.
- **Faults it owns**: torn writes (with flash_log), parameter errors.
