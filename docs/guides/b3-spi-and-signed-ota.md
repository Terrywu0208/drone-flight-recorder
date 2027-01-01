# B3 study guide — SPI staging and signed OTA

Read this first, then the code in the order at the bottom. B3 was
driven by two sentences from resume reviewers: "only I2C/UART
protocols" and "CRC is not authentication". Everything in B3
answers one of those two sentences.

## The one-paragraph version

An OTA image used to be written straight into its boot slot and
trusted because its CRC32 matched. But a CRC is a checksum, not a
signature: anyone can recompute it over a tampered image. Now the
image carries an Ed25519 signature over a manifest of its version,
length, and hashes; both the installer and the bootloader verify it
before the image may boot. And the image no longer lands in the
slot first: it lands on an external SPI NOR flash (the staging
area), and only a verified image is copied into internal flash.
Unverified bytes never occupy a bootable slot.

## Concepts, in the order they bite

**CRC vs signature.** CRC32 detects accidents (bit flips, torn
writes) — it is linear and public, so it cannot detect intent. The
host test `test_tampered_body_signature_rejected` is the whole
argument in one function: flip a byte, recompute the CRC (as an
attacker would), and watch the CRC check pass and the signature
check refuse. If you can explain that test, you can defend the
design.

**The manifest.** The signature does not cover the image bytes
directly; it covers a 44-byte manifest (version, length, CRC32,
SHA-256 of the authenticated region). That keeps the signed
structure small and fixed-size while the hashes bind it to the
exact bytes. The signature itself lives in the body's first 64
bytes — inside the old alignment padding, so the vector-table
offset (+128) did not move.

**Anti-rollback.** A signature proves an image is *authentic*, not
that it is *current* — an old, validly signed, vulnerable image
would pass. So the boot config keeps `min_version`, the floor: it
advances when an image confirms (never before — an unconfirmed
image must not be able to brick the device by raising the floor),
and anything below the floor is refused with reason `downgrade`.

**Staging.** Verification needs the whole image before any of it is
trusted, and the boot slot is the wrong place to hold untrusted
bytes. The SPI flash is a scratchpad with its own failure domain:
a cut during staging touches no internal flash at all, and a cut
during the copy is covered by the M4 rule (no valid header = never
boots). The `ota_stage_t` backend interface is what makes this
testable: production binds the NOR driver, host tests bind a fake.

**SPI itself.** One command = one chip-select window; page program
wraps inside a 256-byte page, so the driver splits writes at page
boundaries (the host fake enforces the wrap, so forgetting to split
fails a test). The simulation war story — the flash model frames
commands on its CS GPIO input, so the platform description has to
wire PA4 into it — is spike S4 in docs/spikes.md. It is the best
interview story in this milestone after the FPU bug.

**The FPU bug.** docs/measurements/b3-signed-ota.md tells it in
full. Short version: hard-float C lets the compiler use FPU
registers for plain 64-bit moves; the bootloader never enabled the
FPU, so the first such instruction faulted silently before any
crypto ran. Host tests cannot see this class of bug at all.

## Reading order

1. `docs/measurements/b3-signed-ota.md` — what was proven, sizes,
   the honest gaps.
2. `docs/spikes.md` S4 — how the SPI model really works and how
   that was established.
3. `firmware/include/flash_layout.h` — layout v2, the body format,
   the manifest fields (all the constants live here).
4. `firmware/drivers/spi_nor/spi_nor.c` + `firmware/bsp/spi.c` —
   the protocol stack, bottom to top.
5. `firmware/core/image_auth.c` — the manifest check (small).
6. `firmware/core/ota_core.c` — the staged flow end to end.
7. `tests/host/test_ota.c` — the negative cases and the matrix;
   read `test_tampered_body_signature_rejected` twice.
8. `firmware/bsp/startup.s` — the FPU fix and its comment.
