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

## CRC, not signatures

Image and record integrity is CRC32/CRC16. That detects corruption
(bit flips, torn writes) with certainty adequate for the threat
model — a drone that must not boot a damaged image. It does not
authenticate: anyone with UART access can push a valid-CRC image.
A production design signs images (the header has a reserved field
for it) and this project says so in its module docs instead of
pretending CRC is security.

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
