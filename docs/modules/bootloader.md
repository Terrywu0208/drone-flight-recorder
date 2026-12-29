# boot/bootloader — dual-slot boot decision

Responsibility: after any reset, announce BOOT_START, read both boot
config pages and pick the valid higher-generation one (BOOT_CONFIG),
validate the target slot's image header + CRC32, then BOOT_JUMP — or
BOOT_ROLLBACK to the active slot when a pending image fails validation,
or BOOT_RECOVERY_UART when nothing valid exists. Read-only by design:
all flash writing (config updates, boot_count) belongs to flash_if /
ota_agent (M3/M4). Marker formats: `docs/uart-protocol.md`.
