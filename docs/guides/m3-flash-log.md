# M3 Guide — A Log That Survives Losing Power, In Plain English

## What this milestone built (one sentence)
Sensor records stopped living in RAM and now land in flash memory,
written so that cutting power at any instant can destroy at most the
record being written — and the next boot finds and recovers everything
that was safely committed.

## The three ideas that do all the work
1. **Flash rules are not RAM rules.** Erased flash reads as 0xFF.
   Programming can only turn 1s into 0s, never back; the only way back
   is erasing a whole sector. The `flash_if` module enforces exactly
   these rules (in simulation, in software, over the memory the
   simulator provides), so the log logic above it cannot cheat.
2. **Commit the checksum last.** Each record is written in two steps:
   everything except its CRC, then the CRC. Power lost in step one →
   the CRC check fails on the partial record. Power lost in step two →
   the CRC is missing or wrong. Either way the partial record is
   *detectably* invalid, and the boot scan stops or skips there.
3. **The boot scan is the recovery.** On boot, the log is read from
   the start: valid records are counted, the first invalid spot is
   examined (clean erased tail = normal end; garbage = a torn write —
   skip past it and keep recovering later records), and new records
   are appended after the last byte that was ever written. Nothing is
   trusted from RAM; the flash is the only memory of what happened.

## What "cut at N points" means here
The test harness can arm a byte budget: "power dies after N more
programmed bytes", across any calls. The host suite cuts inside a
record body, inside the CRC commit, and inside the header — each
time, the recovered state is exactly the records committed before the
cut. In the simulator, a real `machine Reset` after ~14 s of logging
recovered all 123 records written before it.

## Two judgement calls worth knowing
- **The sector header has no magic or CRC** (the layout was fixed
  before this milestone). So a garbage header is recognised by
  *plausibility*: a generation counter means full-sector erase
  cycles, and this flash is rated for roughly ten thousand of those —
  a "generation" of 1.4 billion is not a counter, it's corruption.
  On corruption the sector is recycled and the loss is reported in a
  flag, not silently absorbed.
- **When the sector fills up, it is erased and reused** (generation
  +1). A flight recorder is a ring: the newest data matters most, and
  the erase counter keeps the wear honest. The math: 24-byte records
  in a 256 KB sector ≈ 10,900 records ≈ 3.6 minutes at 50 Hz, so at
  this simulation scale recycling happens often — and every recycle
  is counted, not silent.

## Suggested reading order (30–45 minutes)
1. `firmware/drivers/flash_if/flash_if.h` — the rules of the medium,
   in one header.
2. `firmware/core/flash_log.c` — read `flash_log_append` first (the
   two-phase commit), then `flash_log_init` (the recovery scan).
3. `tests/host/test_flash.c` — the cuts, one test per cut point.
4. `docs/measurements/m3-flash-log.md` — the evidence, including the
   Python cross-check (`tools/log_dump.py` decodes the same bytes
   with the same rules and agrees).

## Honest limits
- The flash behaviour is an enforced software model over simulator
  memory, not a real F746 flash controller; the register-level
  backend is future hardware work behind the same interface.
- Power-cut results are reported per venue and never merged: host
  torn-write model (byte budget) here, Renode reset recovery here;
  the full `make faults` matrix lands in M5.
- Reset in this Renode build needs the reset macro in
  `sim/scripts/load.resc` — a bare `machine Reset` halts the CPU
  (found and fixed in this milestone; the contract was updated).
