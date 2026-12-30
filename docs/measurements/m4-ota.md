# M4 measurements — bootloader write side + OTA (2026-12-30, simulated)

All results simulated (Renode 1.16.1, STM32F746 + host models).
Host results come from the Unity suite; in-simulator results from
scripted console/Robot runs. The two venues are reported separately,
as everywhere in this project.

## Bootloader write side (in-simulator, scripted)

`sim/scripts/verify_boot_flow.sh` (part of `make ci`), marker-driven
(no fixed sleeps — sandbox execution speed varies):

- Confirm path: fixture flash image with pending=B → B boots,
  confirms itself after its self-check, promotes to active; after a
  reset the config reads `gen=3 active=B pending=none`. **PASS**
- Rollback path: pending=B with a never-confirming image
  (`-DAPP_NO_CONFIRM` fixture) → boots consume boot_count 1, 2, 3;
  the 4th boot emits `BOOT_ROLLBACK from=B to=A reason=unconfirmed`
  and jumps to A. **PASS** (exactly 3 tries of B, counted on UART)

## Config store (host)

5 tests: ping-pong generation arbitration, CRC fallback to the older
page, torn saves at both program phases (mid-body, mid-CRC) leaving
the previous winner in force, boot-count persistence across reloads.
**5/5 PASS** (host suite total 34/34).

## OTA power-cut matrix (host torn-write model)

50 cases: the torn-write budget kills the program stream at one of
10 points — body {first, 25%, 50%, 75%, last byte}, header {first,
last byte}, config {first, mid-body, last CRC byte} — crossed with 5
chunk sizes {1, 7, 64, 256, whole}. After each cut the boot decision
is re-derived exactly as the bootloader derives it. **50/50 land on
the old image; zero bricks; no partial image is ever bootable** (the
image header and the config CRC are each programmed last in their
unit, so a cut anywhere leaves that unit invalid). Control cases:
an uninterrupted transfer boots the new image; a declared-CRC
mismatch writes no header at all (`OTA_VERIFY_FAIL reason=crc`) and
the old image boots.

## OTA end-to-end (in-simulator, Robot)

`tests/renode/ota.robot`: the running A firmware receives the
1,328-byte fixture image over UART (char-paced writes — see the
transport note in the M4 guide), `OTA_VERIFY_OK`,
`OTA_PENDING_SET slot=B`, reset, `BOOT_JUMP slot=B`,
`APP_START slot=B version=0.2.0`, `IMAGE_CONFIRMED slot=B`.

Suite status, stated plainly: every step of that sequence has been
observed working in this environment — the full transfer through
OTA_DONE in a Robot run (2026-12-30), the reset macro via
Execute Command lines (console-verified: two full boots), and the
pending-boot confirmation (verify_boot_flow phase 1). The composed
suite itself has not yet produced a complete PASS record here:
three attempts were killed by sandbox runtime restarts (one at
~35 min in — char-paced writes make this suite slow under CPU
throttling), and the suite is part of `make ci`, so it re-runs on
every CI invocation including GitHub Actions. This paragraph is
updated when a complete suite record exists; the claims above it
rest on the per-step evidence, not on the missing record.

## Bugs found by M4 verification (both fixed, both instructive)

1. The bootloader's startup never copied `.data`, so flash_if's
   torn-write budget read as 0 instead of -1 and the bootloader's
   first config save silently aborted as a "torn write" (page erased,
   never programmed). Fixed in the linker script + startup; the
   symptom hunt is written up in the M4 guide.
2. The first version of verify_boot_flow used fixed sleeps before
   resetting; sandbox speed variance made it cut boots mid-flight.
   Replaced by marker-wait driving (`sim/scripts/console_driver.py`).
