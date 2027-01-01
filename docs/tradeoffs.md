# Design tradeoffs

The decisions that shaped this design, what each one cost, and what
would change the answer.

## One log sector, recycled whole (256 KB)

The F746's largest sector is the log region; erase granularity is
the sector, so the log is a single-sector circular store: when it
fills, everything is erased and a new generation begins.
Cost, measured: 24 B/record at 50 Hz fills 256 KB in ≈218 s
(≈10,900 records), i.e. ≈16.5 erase cycles per flight-hour; at the
F7's ~10k-cycle rating that is ≈600 flight-hours of continuous
logging before the sector wears out — acceptable for a recorder
that flies minutes at a time, wrong for a always-on ground station.
Alternatives considered: (a) spread the log over several sectors and
rotate (more code, wear spread ×N, recovery scan must handle
sector ordering); (b) smaller records / lower rate (loses the
"every sample" property the project exists for); (c) external SPI
flash (another part, another failure domain). Verdict: single
sector for v1; the generation/erase counters exist precisely so the
wear is observable, and (a) is the known upgrade path.

## CRC, not signatures — SUPERSEDED by B3 (2027-01-01)

As of M5 this section said: integrity is CRC32/CRC16, which detects
corruption but does not authenticate — anyone can recompute a CRC
over a tampered image. B3 closed exactly that gap: images are now
Ed25519-signed (core/image_auth) and the bootloader verifies the
signature on every boot; CRC32 remains as the corruption check
underneath. Log records stay CRC16 — they are the device's own
data, not code from an untrusted channel, and the threat model for
them is corruption, not forgery. The sections below were added with
B3.

## Signed with a public test key

The repository signs images with a deliberately public TEST keypair
(tools/test_keys/, seed derivable from a constant string). That
makes every test and CI run able to produce verifiable images, and
it means the signatures in this repo authenticate nothing in the
real world — they prove the verification path, not a deployment.
Production injects a real private key at build/manufacturing time;
the device side (public key in firmware/include/sig_pubkey.h) is
structured for exactly that substitution. This is disclosed
wherever the key appears.

## OTA staging on external SPI flash

Received images land in an SPI NOR staging area and are copied to
the boot slot only after CRC + signature verification pass, so
unverified bytes never occupy a bootable slot and a failed or
interrupted transfer leaves internal flash untouched. The cost is
a second flash device and a copy step; the copy's power-cut safety
comes free from the existing rule that a slot without a valid
header never boots. Log storage stays on internal flash: the M3
design (sector isolation, two-phase commit, measured recovery) is
proven there, and moving it would re-open M3 for no gain — the
staging need is about untrusted bytes, which log records are not.

## Bootloader grew to 64 KB

The Ed25519 verifier (vendored ref10-style code, precomputed tables
included) brought the bootloader to 25.4 KB of text. Layout v2
gives it sectors 0–1 (64 KB) — over 2.5x headroom — rather than
squeezing into the old 32 KB sector at 79% occupancy, which is how
bootloaders get stuck unable to take a crypto fix later. A smaller
table-free verifier would have fit more cheaply but is a less
standard, less reviewed implementation; for signature verification
the boring choice wins.

## Polled I2C and polled UART, no DMA, no interrupts for data

At 50 Hz × 20 B and a line-paced OTA protocol, the CPU cost of
polling is noise; the measured bottleneck in simulation was the
test harness, not the guest. Interrupts/DMA would add failure modes
(overruns, priority inversion with the RTOS) to buy bandwidth the
design never uses. The one interrupt in the system is TIM2's
overflow extension for the timestamp clock. Spike S3 records the
full reasoning (docs/spikes.md).

## boot_count persisted BEFORE the jump

Counting a pending image's boots before jumping to it costs one
config write per boot during a trial. The alternative — count after
a successful run — cannot observe a crash loop at all. One extra
flash write per trial boot is the cheapest crash-loop detector
there is.

## Timestamps: TIM2 at 1 MHz, software-extended

A 32-bit µs counter wraps in 71.6 minutes — inside a long flight.
The overflow IRQ extends it to 64 bits in software; the race guard
in timebase_now_us() is the kind of code that looks paranoid until
the first wrap. SysTick was rejected for timestamps: it belongs to
the RTOS, and conflating the two clocks is how jitter measurements
lie.

## Simulation-only, stated once here and everywhere

Every number in this repo is simulated (Renode 1.16.1). The design
choices above are argued from the architecture and from fault
injection, not from bench measurements; the honesty box in the
README lists what hardware could still prove wrong.
