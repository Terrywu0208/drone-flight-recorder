# B3 measurements — SPI staging + signed OTA (2027-01-01, all simulated)

B3 exists because resume reviewers named two gaps in the M0–M5
project: "only I2C/UART protocols" and "CRC is not authentication".
Both are closed here, with the same evidence discipline as the
earlier milestones: every number below is simulated (Renode) or
host-model, and is labelled as such.

## What landed

- **SPI**: register-level SPI1 master (bsp/spi) + an MT25Q-command-set
  NOR flash driver (drivers/spi_nor, bus-abstracted, stored by
  value). The external flash is the OTA **staging** device: received
  images land there and reach a boot slot only after verification.
- **Signed images**: Ed25519 (vendored verify-only orlp/ed25519,
  zlib licence) + the project's own SHA-256 (core/sha256). Manifest
  format and body layout: firmware/include/flash_layout.h.
  Anti-rollback: `min_version` floor in the boot config, advanced
  only when an image confirms.
- **Layout v2**: bootloader 64 KB (sectors 0–1), config pages at
  sectors 2/3. Interface contract v0.7.

## SPI NOR evidence (simulated)

- JEDEC ID read through the production driver: `20 BB 14`
  (Micron; capacity byte 0x14 → 1 MiB, matching the backing store).
- Driver-level probe PASS: 4 KiB subsector erase (neighbouring block
  untouched), 300-byte page program crossing a 256-byte page
  boundary at offset 200, read-back byte-exact.
- The platform finding behind it (the flash model frames commands
  on its chip-select GPIO input; the platform wires PA4 to it) is
  spike S4 in docs/spikes.md, including the rejected intermediate
  theories.
- Host suite: the driver is also tested against a fake chip that
  enforces real NOR rules (AND-program, in-page wrap, WEL latch):
  6 tests, including cross-page program and erase isolation.

## Crypto validation

- Vendored verifier vs RFC 8032 section 7.1: TEST 1/2/3 verify;
  tampered signature and wrong key rejected (host harness).
- Host signer (tools/ed25519_sign.py, pure Python) reproduces the
  RFC 8032 TEST 1 and TEST 2 public keys and signatures
  byte-for-byte; pack_image.py signs every image it builds with it.
- SHA-256 vs FIPS 180-4 vectors, plus chunk-invariance across five
  chunk sizes over 10 KB.
- End-to-end on the target (simulated): a probe ELF calling the
  production image_auth_verify() on the real 40,616-byte signed
  slot-B image returned OK; the bootloader then booted it
  (verify_boot_flow PASS).

## Negative tests (the point of the milestone)

Host suite 47/47 total (was 35/35 at M5; +6 spi_nor, +2 sha256,
+4 OTA security cases, matrix re-run):

- Tampered body with the CRC32 **recomputed to match** (the attack
  CRC cannot see): rejected, OTA_ERR_SIG, old image boots.
- Signature from a different key: rejected.
- Signature stripped (all zero): rejected.
- Validly signed image below the anti-rollback floor: rejected at
  OTA begin (OTA_ERR_DOWNGRADE) and by the boot decision mirror.
- The 50-case power-cut matrix, re-aimed at the staged flow's
  copy/commit phase: 50/50 cases boot the old image, 0 bricks.

In simulation:

- Forged fixture (signature zeroed, header CRC recomputed, pending
  slot B): `BOOT_ROLLBACK from=B to=A reason=bad_signature`, the
  signed image in A boots. A CRC-only bootloader would have run the
  forged image.
- verify_boot_flow: PASS (confirm + promote, min_version printed in
  BOOT_CONFIG) and PASS (3 unconfirmed boots → rollback), on signed
  fixtures.
- App boot with the production image: `STAGE_READY jedec=20bb14
  capacity=1048576` between LOG_READY and RTOS_START — the SPI
  probe runs in the real boot path.
- verify_log_recovery: PASS (115 records recovered across a reset)
  on the final binaries.
- OTA robot suite (the composed end-to-end transfer): one attempt
  ran ~25 minutes in this sandbox without completing its single
  char-paced test and was stopped to free the CPU for the recovery
  diagnosis above; no composed PASS record exists yet — the same
  status M4/M5 closed with. Every step of the staged flow is
  independently evidenced (host matrix, verify_boot_flow, the
  forged-image run, STAGE_READY in the production boot); the one
  step not yet observed end-to-end in simulation is the app-side
  staged transfer completing (OTA_VERIFY_OK from the staged path),
  and this document does not claim it.
- CI status (2027-01-01): `.github/workflows/ci.yml` went live
  today. The first two cloud runs (53110919451, 53113202736) failed
  at the "Install Renode 1.16.1" step: the .deb depends on
  `dotnet-runtime-8.0`, which the runner's default apt sources do
  not carry. The workflow now registers the Microsoft package
  repository (packages-microsoft-prod.deb) before installing
  (commit 0b0b108). A follow-up patch pinned the runner to
  `ubuntu-24.04`: the floating `ubuntu-latest` image had moved to
  26.04, which dropped dotnet-runtime-8.0 again. Both failures are
  runner infrastructure — they say nothing about the firmware or
  the suites, which never got to run. The fixed run was triggered
  and its result is pending at the time of writing; when it lands,
  this line gets updated with the composed-suite outcome either
  way.

## Sizes (cross-built, -O1)

- Bootloader: 25,452 bytes binary (text 25,424) — the verifier's
  precomputed tables dominate; layout v2 gives it 64 KB (>2.5x
  headroom). It would not have fit the old 32 KB sector with any
  margin worth having; see docs/tradeoffs.md.
- Application: 40,648 bytes binary (includes the SPI/NOR stack and
  the verify subset for install-time checks).

## The bug this milestone is proudest of

First integration, the bootloader died silently after BOOT_CONFIG:
the compiler had emitted FPU register moves (VLDR/VSTR) for the
64-bit constant stores in the vendored SHA-512 initialisation, and
nothing had enabled the FPU — a NOCP UsageFault into the default
handler. On host the same code passed everything. Fix: enable the
FPU in the bootloader's Reset_Handler before any C runs
(firmware/bsp/startup.s, with the story in a comment). The app was
never exposed: the FreeRTOS port enables the FPU at scheduler
start, and all app-side verification runs inside tasks. Lesson
recorded: hard-float builds need the FPU enabled by whoever runs
first, and "works on host" says nothing about it.

## Honest gaps

- The signing key is a public TEST fixture (seed derivable from a
  constant string, disclosed in tools/test_keys/ and
  docs/tradeoffs.md). The verification path is real; the deployed
  trust is not, by design, so CI can sign.
- Boot-time verification cost is not separately timed: it completes
  inside normal boot in every run above, but this sandbox's
  throttling makes wall-clock timings meaningless, and no virtual-
  time figure was captured. Not claimed anywhere.
- The SPI NOR model's writes are instantaneous (WIP hard-wired 0),
  so program/erase timing and busy-poll behaviour are correct by
  construction and read-back, not measured. Same class of limit as
  the I2C recovery note in docs/fault-injection.md.
- Composed-suite status for ota.robot is stated on its own line
  above, exactly as observed; the staged OTA flow's every step is
  independently evidenced by the host matrix, verify_boot_flow, and
  the forged-image run regardless.

## Resume backfill draft (numbers from this document only)

- Added an SPI NOR flash as OTA staging (register-level SPI driver
  + datasheet-command-set flash driver, JEDEC-probed in Renode
  simulation): firmware images now land on external flash first and
  reach a boot slot only after verification, so unverified bytes
  never occupy a bootable slot.
- Implemented Ed25519-signed OTA with anti-rollback (vendored
  verify-only Ed25519 + hand-written SHA-256): bootloader and
  installer verify a signed manifest on every boot/install; forged
  images with recomputed CRCs and downgrades are rejected in host
  tests and in simulation (50/50 power-cut cases still boot a valid
  image, 0 bricks).
- Diagnosed a silent boot hang to FPU-not-enabled NOCP faults from
  compiler-emitted VFP moves in hard-float C; fixed by enabling the
  FPU in the bootloader reset handler — host tests had passed
  throughout, the fault existed only on target.
