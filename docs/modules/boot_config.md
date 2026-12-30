# Module: boot_config

`firmware/core/boot_config.{h,c}` — the ping-pong boot configuration
store, shared by the bootloader, the application and ota_core.

## What it does

Two flash pages (sectors 1 and 2, one 32 KB page each) hold the boot
configuration: active slot, pending slot, boot_count, confirmed flag.
`boot_config_load()` returns the page that is valid (magic + CRC32)
with the higher generation; with no valid page it returns safe
defaults (active A, no pending). `boot_config_save()` writes the new
contents to the OTHER page with generation+1 and the CRC word
programmed last.

## Why this shape

The configuration is the one piece of state a failed update must
never corrupt. Ping-pong + CRC-last gives the same guarantee as the
log's two-phase commit: a power cut anywhere in a save leaves the
previous page as the valid winner, and the interrupted decision is
simply re-derived on the next boot. Generation numbers double as a
write counter, so wear and update attempts are auditable after the
fact (`BOOT_CONFIG gen=<n>`).

## Failure behaviour

- One page corrupt → the other page wins (tested: CRC fallback).
- Save cut mid-body or mid-CRC → the new page fails validation, the
  old page still wins (tested at both cut points).
- No valid page → defaults; the bootloader boots slot A if it
  validates, else tries B, else recovery. A device that lost both
  config pages still boots a valid image.
