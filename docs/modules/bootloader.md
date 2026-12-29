# boot/bootloader — dual-slot boot decision

Responsibility: after any reset, announce BOOT_START, read both boot
config pages and pick the valid higher-generation one (BOOT_CONFIG),
validate the target slot's image header + CRC32, then BOOT_JUMP — or
BOOT_ROLLBACK to the active slot when a pending image fails validation,
or BOOT_RECOVERY_UART when nothing valid exists. Read-only by design:
all flash writing (config updates, boot_count) belongs to flash_if /
ota_agent (M3/M4). Marker formats: `docs/uart-protocol.md`.

Fallback rule (ruling 2026-12-29, after P3's farm caught the gap): the
fallback applies to **whichever slot was the target** — if the *active*
image fails validation and the other slot holds a valid image, the
bootloader rolls back to it instead of entering recovery. Rationale: the
target device flies out of reach; a UART recovery console with a valid
image sitting unused in the other slot is a brick by another name.
BOOT_RECOVERY_UART is reserved for "no valid image anywhere". The
fallback is re-derived on every boot (not persisted) until flash_if can
record it (M3/M4). Regression: `tests/renode/rollback.robot`.
