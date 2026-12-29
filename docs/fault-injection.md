# Fault-injection suite

Every fault names its **venue** honestly. A fault that stock Renode cannot
model is tested on the host and labelled host-tested — it is never described
as Renode-tested.

| Fault | Venue | Expected behaviour |
|---|---|---|
| Sensor freeze (values stop changing) | Renode (stop property updates) | health_task flags stale within a bounded window; fault record logged; no hang |
| Sensor absent / wrong address (NACK) | Renode (omit or move registration) | clean driver error; degraded mode; retry policy visible in log |
| Garbage / short reads | Renode via DummyI2CSlave on a test bus + host fake bus | driver rejects (ID/range checks); no corrupt record reaches the log |
| Bus lockup / stuck SDA, controller timeout | **Host unit tests only** (stock Renode has no pin-level bus or timeout model) | timeout fires; 9-pulse recovery attempted; error counted |
| Power cut during logging | Host fault-injecting flash backend (torn writes) + Renode hook-point resets (atomic writes) | loss ≤ uncommitted tail; scan-on-boot recovery; numbers reported per venue, never merged |
| Power cut during OTA update | Renode hook points (before erase / mid-program / after program / pre-confirm / post-confirm) + host torn-config tests | rollback or valid new image; 0 bricks in N runs (simulated) |
| Corrupted image (bit flip, truncation) | Host-generated images pushed over UART | CRC rejects; device stays on the old slot |
| Log region wraps / fills | Host + Renode long virtual run | oldest data overwritten by design; wrap counter and gap visible to log_dump; live records never corrupted |
| Task stall (logger blocked) | Renode test build with stall hook | ring drop counter increments — loss is counted, never silent; health flags it |

## Power-cut honesty rule

Renode flash writes are atomic, so a Renode reset test proves recovery from
*resets at defined execution points*, not from electrical power loss. The
torn-write cases live in the fault-injecting flash backend (sector erase,
program-only-clears-bits AND semantics, interruption at a chosen byte offset,
deterministic seed). Reports always carry two separate lines:

1. Host fault model: recovery under torn writes at all offsets.
2. Renode: recovery under resets at M defined execution points, atomic writes.

Real-flash torn-write safety is explicitly **not** proven by this project;
hardware validation is a post-gate upgrade.
