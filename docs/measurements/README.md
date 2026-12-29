# Measurements

One file per measurement campaign, named `YYYY-MM-DD-<topic>.md`. Every file
states: what was measured, the exact setup (Renode version, clock tree,
AdvanceImmediately setting, build), the raw numbers, and the venue
(Renode / host fault model / SITL). Simulated numbers are labelled simulated.

## The three closing numbers (targets — all TBD until measured)

1. **Sampling under load:** sustained samples/s, sample-loss % (counted drops),
   task jitter p50/p99 — simulated, Renode virtual time. Source milestone: M2, re-measured M5.
2. **Power-cut logging:** max records lost per cut + recovery time to logging
   again — simulated, reported per venue (see `docs/fault-injection.md`). Source: M3.
3. **OTA robustness:** rollback success N/N across the defined cut-point set,
   zero bricks — simulated. Source: M4.

Resume bullets are updated only from files in this directory, never from memory.
