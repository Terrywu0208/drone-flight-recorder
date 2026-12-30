# M4 study guide — the bootloader becomes read/write, and OTA

Prerequisites: the M3 guide (flash discipline). M4 is where an update
can go wrong in every interesting way, and where the design earns
its keep: **no single power cut, at any point, can brick the device.**

## The one-sentence version

An update is a sequence of atomic commits, each artifact validated
by a CRC that is programmed last: body → header → config → the new
image's own self-confirmation. Interrupt any step and the system
falls back to the last fully committed state.

## Reading order

1. `firmware/core/boot_config.{h,c}` + `docs/modules/boot_config.md`
   — the ping-pong config store (15 minutes).
2. `firmware/boot/bootloader.c` — the boot decision tree; trace all
   four pending-slot outcomes (promote / count / roll back / boot).
3. `firmware/core/ota_core.{h,c}` + `docs/modules/ota_core.md` —
   why the header is written last.
4. `firmware/app/ota_agent.c` — the wire protocol; then
   `firmware/app/main.c:confirm_if_pending` — where an image earns
   promotion.
5. `tests/host/test_ota.c:run_cut_case` — the 50-case matrix; read
   one case end to end.

## Key decisions, and why

- **boot_count is persisted BEFORE the jump.** A crash-looping image
  never runs cleanly enough to be counted afterwards; counting first
  is the only scheme where "3 tries" means 3.
- **The application confirms, not the bootloader.** Only the app
  knows its self-check passed (sensor probe + first real reading +
  log init). The bootloader's job is to bound the damage when
  confirmation never comes.
- **The image header is the commit point.** A slot with a partial
  body has no header and is invisible to the boot path — this is
  what makes the 50-case matrix provable rather than hopeful.
- **Rollback of a corrupt pending image is persisted** (pending
  cleared), so a bad push costs one fallback, not a retry loop.

## The .data bug (interview-grade debugging story)

Symptom: the bootloader erased config page B and then "saved"
nothing — the app, running the identical store code, saved fine.
Root cause chain: the bootloader's minimal startup copied no `.data`
section; `flash_if`'s torn-write budget is an initialised variable
(-1 = disarmed); uninitialised RAM reads 0; budget 0 means "a torn
write strikes at the first byte", so every program call returned
FLASH_ERR_TORN — a fault-injection path firing in production because
of a missing 6-instruction copy loop. The erase (a memset, not gated
by the budget) worked, which made the symptom look like a flash
problem instead of a startup problem. Fixes: `_sdata/_edata/_sidata`
in the bootloader linker script + the copy loop in its startup. The
general lesson: **a module with initialised state is only as correct
as the startup code that initialises it — and "works in the app,
fails in the bootloader" is a startup-code smell, not a logic smell.**

## Transport note (why the tests write char-by-char)

The Renode terminal tester loses bytes when a whole line is written
to this UART model at once — the guest polls RX every 2 ms and the
model's receive path does not queue a burst. Char-paced writes with
emulation time between them are reliable (probe-verified). On real
hardware this is a non-issue (the UART has a FIFO and the sender is
paced by the 1024-byte ACKs); the protocol itself is unchanged. S3
(DMA) was resolved on the back of this finding — see docs/spikes.md.

## Numbers to be able to quote

- 50/50 host cut-matrix cases land on a valid image, 0 bricks.
- K=3 unconfirmed boots, then rollback (BOOT_TRIES_MAX).
- Config generations increment on every persisted decision — the
  boot history is auditable from `BOOT_CONFIG gen=<n>` alone.
