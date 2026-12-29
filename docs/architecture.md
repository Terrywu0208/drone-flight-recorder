# Architecture

Status: design (approved 2026-12-28). Code arrives milestone by milestone; this
document is the contract the code is written against.

## Axis

Every module serves one of: **(a)** flight data must not be lost or silently
corrupted, **(b)** a failed update must never brick the device. A feature that
serves neither is cut.

## Module boundaries

| Module | Responsibility | Notes |
|---|---|---|
| `firmware/bsp` | Clock tree (as simulated), GPIO, UART console, register-level I2C bus driver with timeout + bus-recovery API | Only module besides drivers that touches peripheral registers |
| `firmware/drivers/bme280` | Hand-written from the Bosch datasheet: probe (chip ID 0x60), config, burst read, fixed-point compensation. No vendor HAL | Host-testable: must not include FreeRTOS headers |
| `firmware/drivers/flash_if` | Flash abstraction: erase / program / read, plus a fault-injecting simulation backend (see `docs/fault-injection.md`) | Shared by flash_log and bootloader |
| `firmware/core/ring_buffer` | Lock-free SPSC ring, interrupt producer → logger consumer, drop counter | A dropped sample is always counted, never silent |
| `firmware/core/record` | Record format: sequence no, virtual timestamp, payload, CRC16; framing + resync on corrupt bytes | Corruption is detectable and recoverable |
| `firmware/core/flash_log` | Append-only circular log over dedicated flash sectors; commit marker written last; scan-on-boot recovery; wear counters | Bounds data loss on power cut |
| `firmware/core/health` | Freeze/stale detection, bus error counters, degraded-mode flag | Faults surface; nothing hangs silently |
| `firmware/boot/bootloader` | Dual-slot boot: header (magic, version, length, CRC32, confirmed flag), boot-count + auto-rollback, recovery UART path | Never self-updated in this project |
| `firmware/boot/ota_agent` | App-side: receive image over UART into the inactive slot, verify CRC, set pending, reboot | |
| `firmware/app` | FreeRTOS task wiring only — no business logic | |
| `tools/telemetry_monitor` | Python: live MAVLink monitor (PX4 SITL) + ULog replay analyser, one internal record model | ULog is not MAVLink; two adapters, no false "replay over MAVLink" claim |
| `tools/log_dump` | Python: parse a flash-log image exported over UART; verify sequence/CRC; report gaps | |

Boundary rules: tasks call modules, modules never call tasks; drivers never
include FreeRTOS headers; `flash_log` and the bootloader share `flash_if` and the
format headers, nothing else.

## FreeRTOS tasks

| Task | Priority | Trigger | Job |
|---|---|---|---|
| `sensor_task` | high | timer (target 50 Hz; confirmed by M2 spike) | burst-read BME280, compensate, timestamp, push record to ring; feed health |
| `logger_task` | medium | ring threshold + periodic flush | drain ring → flash_log append; batch writes to limit erase cycles |
| `health_task` | medium | 1 Hz | freeze/stale/bus checks; on fault: bus recovery attempt, degraded flag, fault record |
| `telemetry_task` | low | 5 Hz | status + latest sample over UART |
| `ota_task` | low | UART command (suspended otherwise) | ota_agent state machine |

Static allocation where practical; `configASSERT` and stack-overflow checking ON
in simulation builds; heap_4.

## Flash layout (simulated STM32F746, 1 MB, sector map per RM0410)

Full addresses and formats: `docs/flash-layout.md` (the P3-facing document).
Summary: bootloader 32 KB @ 0x08000000 (sector 0); boot config A/B in their
own 32 KB sectors 1/2 (ping-pong, generation counter + CRC — a torn config
write must lose to the older valid copy; this is where torn-write
correctness is enforced in our code and tested against the fault-injecting
flash backend); slot A 384 KB @ 0x08020000 (sectors 4–5); slot B 256 KB @
0x08080000 (sector 6), usable image size capped at 256 KB; log region
256 KB @ 0x080C0000 (sector 7), never sharing a sector with code or config.
Target platform is STM32F746 since spike S1 (2026-12-29) — the STM32F4 I2C
controller model cannot run repeated BME280 transactions; see
`docs/spikes.md`.
