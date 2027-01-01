# P1 PLAN (APPROVED by central chat, 2026-12-28)

# Fault-Tolerant Flight Data Recorder with Fail-Safe OTA Bootloader (STM32 / FreeRTOS, Renode simulation)

Status: APPROVED 2026-12-28 (rulings A/B/C all as proposed). Repo created 2026-12-28; M0 spikes start 2027-01-06. No product code written yet. All numbers below are targets to be measured (simulated), not results.
Owner: Terry Wu. Manager chat: this side chat. Central dispatch: "Should I switch to embedded engineering" (9da5dad1-d9dd-4574-af5e-5474ef7cdb53).

---

## 0. One-sentence thesis (the axis everything must serve)

A machine that flies away and may not come back: its flight data must not be lost or corrupted, and a failed firmware update must never brick it.
Every feature must answer which half it serves — (a) data integrity under faults/power loss, or (b) update safety. If it cannot answer, it is cut. No motor control, no LoRa, no phone app.

## 1. Verified platform facts (researched 2026-12-28, sources cited)

### 1.1 Target board in Renode — DECISION NEEDED (deviation from the original approved wording)
- There is **no stock Nucleo-F446RE board in Renode**. Official supported-boards list has STM32F4 Discovery and Nucleo-64 (F103 demo), plus CPU platforms stm32f4 / stm32f412 / stm32f429. A community F446RE project had to ship its own `nucleo_f446re_custom.repl`.
  Source: https://renode.readthedocs.io/en/latest/introduction/supported-boards.html ; https://github.com/prdktntwcklr/renode-example
- **Original plan: primary target = STM32F407 / STM32F4 Discovery.** Superseded by spike S1 (2026-12-29, `docs/spikes.md`): 1.16.1's `STM32F4_I2C` controller never calls `FinishTransmission()`, which poisons the BME280 model after the first transaction — proven from source and with four firmware-sequence variants; no driver-side workaround exists.
- **Current target (from 2026-12-29): STM32F746, `platforms/cpus/stm32f746.repl`** (Cortex-M7) with our no-SVD overlay in `sim/platforms/`. Its `STM32F7_I2C` passed the S1 stress test: 1000x (chip-ID read + 8-byte burst read), 0 failures, Renode 1.16.1 pinned. If the 2027-01-19 gate decides to buy a real board, an F7-class board (Nucleo-F767ZI / STM32F746G-Discovery) keeps hardware aligned with the simulation target.
- Known missing/unmodelled on stm32f4.repl: ADC/DAC/SDIO/DCMI/WWDG absent (reads 0 + warning — firmware can silently "pass" on wrong data; we use none of these), USB is a tagged stub, FSMC is plain memory.

### 1.2 BME280 — built-in, good news (verified from source)
- Renode upstream has `I2C.BME280` (`src/Emulator/Peripherals/Peripherals/I2C/BME280.cs`): chip ID 0xD0 = 0x60, soft reset 0xE0/0xB6 works, calibration 0x88-0xA1 + 0xE1-0xF0 populated with synthetic coefficients, data regs 0xF7-0xFE with burst-read auto-increment, compensation reverse-engineered from the datasheet so a correct hand-written compensation routine round-trips.
  Registration (to smoke-test day 1): `bme280: I2C.BME280 @ i2c1 0x76`
- Limits: CtrlMeas/Status are stored values only — **no forced-mode conversion timing, no measuring/im_update status behaviour**. Driver must not depend on status-polling semantics in Renode tests.
- Feeding values: set `Temperature` / `Pressure` / `Humidity` properties from Monitor/.resc/IronPython; each set re-encodes raw registers immediately. **No RESD support for BME280** — time-series feeding = scripted property changes over virtual time.

### 1.3 Known Renode traps (must be spike-tested in W1, before design hardens)
1. **I2C model traps — RESOLVED by spike S1 (2026-12-29, full evidence in `docs/spikes.md`):** (a) Renode 1.17/1.17.1's stm32f4.repl moves all I2C buses to the F1-style model of issue #1132 — rejected, along with the whole 1.17.1 line (our test ELF also produced no UART output there). (b) The "unverified report" is now **verified**: 1.16.1's STM32F4_I2C never calls `FinishTransmission()` on STOP, sticking BME280 in its Reading state after the first transaction; four firmware sequences all fail identically. **Decision: pin Renode 1.16.1; target STM32F746 (STM32F7_I2C), which passed 1000x stress with 0 failures.**
   Sources: https://github.com/renode/renode/issues/1132 ; `docs/spikes.md` S1.
2. **SysTick on the F746 platform = 216 MHz** per `stm32f746.repl` (`systickFrequency: 216000000`). configCPU_CLOCK_HZ must match the .repl, or every timing/jitter number is fiction. We document the simulated clock tree in README and never mix it with real-HW numbers. (The F4 Discovery figure was 72 MHz; superseded with the platform.)
3. **DMA circular mode unverified:** stm32f746.repl instantiates dma1/dma2 as `DMA.STM32DMA`, but circular/double-buffer/NDTR-reload/half-transfer-interrupt timing are unverified. **Design rule: the recorder must work with interrupt + ring buffer first (baseline); DMA is adopted only if spike S3 proves circular + HT/TC interrupts behave. S3 deferred to the M2 design point.**
4. **Flash writes are atomic in Renode — there is NO torn-write / power-cut model, and no file-backed flash persistence in stock Renode** (only whole-emulation Save/Load snapshots). See section 5 for how the plan stays honest about this.
5. **Not cycle-accurate:** virtual time is instruction-count based (default 100 MIPS quanta), no pipeline/cache modelling, no clock drift, no silicon errata, no brownout. All timing results are labelled "simulated, Renode virtual time".
6. NVIC/PendSV/SysTick/UART IRQ/IWDG reset are demonstrated working with FreeRTOS by two community projects (FreeRTOS V11.1.0 and V11.3.1 on F4 Discovery / F407VG). No official Antmicro FreeRTOS demo exists — do not cite one.

### 1.4 PX4 SITL + public logs (verified)
- Headless SITL without building: prebuilt SIH package (`PX4_SIM_MODEL=sihsim_quadx px4 -d`, daemon/CI mode) or Docker `px4io/px4-sitl`. MAVLink: GCS on UDP 14550, offboard API on UDP 14540. Monitor pattern (official pymavlink guide): `mavutil.mavlink_connection('udpin:localhost:14540')`, wait_heartbeat, recv_match.
- PX4 failure injection exists: `SYS_FAILURE_EN=1` + `failure <component> <type>` (gyro/accel/baro/gps/battery/motor...; types ok/off/stuck/garbage/wrong/slow/delayed/intermittent). ACK does not prove the simulator applied it — verify by observing the data change.
- Public logs: **logs.px4.io** (Flight Review), CC-BY, bulk `download_logs.py`, parse with `pyulog`. Logs are **ULog (.ulg), not MAVLink** — the telemetry tool needs two adapters (live MAVLink via pymavlink; .ulg via pyulog) feeding one internal record model. Never claim a .ulg was "replayed over MAVLink" unless actually re-emitted as MAVLink.
  Sources: https://docs.px4.io/main/en/dev_log/flight_log_analysis_statistical ; https://docs.px4.io/v1.18/en/debug/failure_injection ; https://mavlink.io/en/mavgen_python/

## 2. System architecture

### 2.1 Module map (C firmware, one responsibility each)

| Module | Responsibility | Serves axis |
|---|---|---|
| `bsp/` board support: clock tree (as simulated), GPIO, UART console, I2C bus driver (register-level, timeout + bus-recovery API) | Only module that touches peripheral registers outside drivers | both (foundation) |
| `drivers/bme280` hand-written from datasheet: probe (chip ID), config, burst read, datasheet compensation (fixed-point), no vendor HAL | Sensor correctness | (a) |
| `drivers/flash_if` flash abstraction: erase/program/read + **fault-injecting simulation backend** (see 5.2) | Makes power-loss semantics testable honestly | (a)(b) |
| `core/ring_buffer` lock-free SPSC ring (DMA/interrupt producer -> logger consumer), drop counter | No silent loss: every dropped sample is counted | (a) |
| `core/record` record format: seq no, virtual timestamp, payload, CRC16 per record; framing/resync on corrupt bytes | Corruption is detectable and recoverable | (a) |
| `core/flash_log` append-only circular log over flash sectors: commit marker written last, scan-on-boot recovery, wear counters | Bounded data loss on power cut | (a) |
| `core/health` sensor watchdog: freeze/stale detection (value + timestamp unchanged N samples), bus error counters, degraded-mode flag | Faults surface, never hang silently | (a) |
| `boot/bootloader` dual-slot (A/B) boot: image header (magic, version, length, CRC32, confirmed flag), boot-count + auto-rollback, recovery UART path | Update failure never bricks | (b) |
| `boot/ota_agent` (app-side) receive image over UART into inactive slot, verify CRC, set pending flag, reboot | (b) |
| `app/tasks` FreeRTOS wiring only — no business logic in tasks | — |
| `tools/telemetry_monitor` (Python, host) MAVLink live monitor + ULog replay analyser | Validation evidence | (a) |
| `tools/log_dump` (Python, host) parse flash-log image exported over UART, verify seq/CRC, report gaps | Validation evidence | (a) |
| `tests/host` Unity tests with fake bus / fake flash | — | — |
| `tests/renode` Robot Framework suites (.robot) | — | — |
| `sim/` .repl overlay, .resc scripts, Python fault-injection scripts, pinned Renode version file | — | — |

Boundary rules: tasks call modules, modules never call tasks; drivers never include FreeRTOS headers (host-testable); flash_log and bootloader share `flash_if` and the image/record format headers, nothing else.

### 2.2 FreeRTOS task architecture

| Task | Priority | Period / trigger | Job |
|---|---|---|---|
| `sensor_task` | high | timer, target 50 Hz sampling (W2 spike confirms achievable virtual rate) | burst-read BME280, compensate, timestamp, push record to ring; feed health monitor |
| `logger_task` | medium | queue/ring threshold + periodic flush | drain ring -> flash_log append; batch writes to limit erase cycles |
| `telemetry_task` | low | 5 Hz | emit status + latest sample over UART (MAVLink-lite framing in Phase 1: real MAVLink messages via a minimal C encoder, or framed text in trial — decided at M4, see risks) |
| `health_task` | medium | 1 Hz | check freeze/stale/bus errors; on fault: attempt bus recovery (9 SCL pulses + STOP, in driver API), mark degraded, log fault record |
| `ota_task` | low, suspended unless commanded | UART command | run ota_agent state machine |

Queues: sensor->logger via the SPSC ring (not a FreeRTOS queue — the ring IS the measured object); fault events via a small FreeRTOS queue to logger so fault records land in the same log.
Stack/heap: static allocation where practical, configASSERT + stack-overflow checking ON in simulation builds (per community practice), heap_4.

Data flow:
BME280 --I2C--> sensor_task --ring--> logger_task --flash_if--> flash_log (circular)
health_task watches sensor_task heartbeat + sample variance; faults -> fault record -> same flash_log.
UART console: telemetry out, log_dump out, OTA in (mutually exclusive modes, explicit command switch).

### 2.3 Flash layout (simulated STM32F746: 1 MB flash, sector map per RM0410; full detail in `docs/flash-layout.md`)
- Sector 0: bootloader 32 KB (fixed, never self-updated in this project); sectors 1/2: boot config A/B (32 KB each, ping-pong); sector 3 reserved
- Slot A: sectors 4-5 (384 KB); Slot B: sector 6 (256 KB) — usable image size capped at 256 KB so one linker layout serves both
- Log region: sector 7 (256 KB) at the end, circular; log never shares a sector with code slots
- Boot config: two redundant config pages (ping-pong with generation counter + CRC) — the single source of truth for active slot / pending slot / boot count; a torn config write must lose to the older valid copy (this is where torn-write honesty is enforced in OUR code, tested against the fault-injecting flash backend)

## 3. Milestones (Terry <= 3h/day; estimates in Terry-hours)

### Phase 0 — Trial (2027-01-06 – 01-19, <= 42h total) — the go/no-go phase

**M0 Environment + spikes (Jan 6-8, ~8h)**
- Renode pinned install, target .repl boots a hello-world ELF, UART analyzer + Robot smoke test green. **[Agent-side done early, 2026-12-29: Renode 1.16.1 pinned, hello + stress ELFs green on the F746 platform.]**
- Spike S1 (I2C): 1000x repeated BME280 write->read on each candidate bus/version combo; pick the clean combo, document it. **[DONE 2026-12-29: F4 controller model disqualified (FinishTransmission), F7 passes 1000x/0 fails; target moved to STM32F746 — `docs/spikes.md`.]**
- Spike S2 (clock): confirm SysTick/virtual-time behaviour; record the simulated clock tree. **[DONE 2026-12-30: SysTick 216 MHz; TIM2 verified counting (PSC=9 -> 1 MHz timebase decision) — `docs/spikes.md`.]**
- Spike S3 (DMA, time-boxed 2h): circular mode + HT/TC interrupt probe. Result is a yes/no note, not code the design depends on. **[Deferred to the M4 design point, decided 2026-12-30: no DMA consumer exists in the M2 architecture; first plausible consumer is UART OTA — see `docs/spikes.md`.]**
- Daily 30-min Embedded C drills run inside this phase (volatile, bit ops, struct padding, ring buffer) — drills produce the ring_buffer module, not throwaway exercises.
- Acceptance: spikes written up in `docs/spikes.md` with pass/fail evidence; hello + BME280 chip-ID read over UART.

**M1 BME280 driver, bare-metal -> polled — DONE 2026-12-30 (agent-executed per Terry's revised assignment; guide in `docs/guides/m1-bme280-driver.md`)**
- Register-level I2C driver + BME280 driver (probe/config/burst read/fixed-point compensation), polled loop, UART print of T/P/H.
- Host unit tests: compensation against datasheet worked example values; driver against fake bus (incl. NACK path).
- Acceptance: simulated values set via Renode properties round-trip through the C compensation to within datasheet tolerance; chip ID 0x60 checked at boot; NACK (sensor registered at wrong address / omitted) produces a clean error, not a hang.

**M2 FreeRTOS pipeline + first fault — DONE 2026-12-30 (guide: `docs/guides/m2-freertos-pipeline.md`; measurements: `docs/measurements/m2-pipeline.md`)**
- FreeRTOS (pinned V11.x, ARM_CM4F, heap_4) with sensor/logger/telemetry tasks + ring; jitter + drop instrumentation (counters exported over UART).
- Fault injection #1: sensor freeze (stop property updates) -> health_task detects within a bounded window, logs fault record, system keeps logging the fault state instead of hanging.
- Acceptance: 10-minute virtual run, sample rate / drop count / jitter p50/p99 measured (simulated) and recorded in `docs/measurements/`; freeze fault detected and logged; Robot suite covers boot banner + sample output + freeze detection.
- **Jan 19 GATE (owned by central chat, not this plan):** interest score, Nucleo purchase decision, schedule confirmation. This plan's Phase 1 assumes "go"; a "no-go" archives at M2, which still leaves a complete, honest trial repo.

### Phase 1 — Simulation-complete (Jan 20 – Feb 28, ~55-65h)

**M3 flash layer + log storage — DONE 2026-12-30 (guide: `docs/guides/m3-flash-log.md`; measurements: `docs/measurements/m3-flash-log.md`)**
- flash_if with two backends: (i) Renode flash controller, (ii) fault-injecting backend (host + in-sim mock) that models sector erase, program-only-clears-bits, and torn writes at a chosen byte offset.
- flash_log circular append + scan-on-boot recovery; log_dump host tool.
- Acceptance: cut-at-N-points test (section 5.3) — data loss bounded to at most the uncommitted tail, quantified: max records lost + recovery time (simulated); host tests prove torn-commit recovery.

**M4 Dual-slot bootloader + OTA (Feb 3-14, ~18h) — DONE 2026-12-30 (docs/measurements/m4-ota.md)**
- Bootloader: header verify (CRC32), boot-count rollback (unconfirmed image gets K=3 boots then rollback), config ping-pong.
- ota_agent over UART; host script pushes an image, incl. corrupted and truncated variants.
- Acceptance: N=50 simulated update interruptions at hook-defined points (before erase / mid-program / after program / before confirm / after confirm) -> rollback or valid boot in 50/50, zero bricks (simulated, honestly labelled — see 5.3); bad-CRC image never boots.
- Telemetry framing decision (the open M4 question from section 3): framed text stays. The UART became a text command channel for OTA in M4; a binary MAVLink encoder on the same wire would complicate the line protocol for no measured benefit. The C-side MAVLink encoder — designated first cut — is cut.

**M5 Fault suite + telemetry validation (Feb 15-28, ~20h) — DONE 2026-12-30 (docs/measurements/m5-final-numbers.md, m5-validation.md; docs/fault-injection.md)**

**B3 Expansion — SPI staging + signed OTA (added 2027-01-01 on reviewer feedback: "only I2C/UART protocols" and "CRC is not authentication") — DONE 2027-01-01 (docs/measurements/b3-signed-ota.md; contract v0.7)**
- S4 spike: SPI NOR model feasibility (Micron_MT25Q on SPI1; the CS wiring finding) — `docs/spikes.md`.
- bsp/spi + drivers/spi_nor (JEDEC probe, page program, subsector erase), host-tested against a NOR-rules fake.
- Ed25519-signed images (vendored verify-only orlp/ed25519 + project SHA-256), manifest format in flash_layout.h; anti-rollback min_version in boot_config; layout v2 (bootloader 64 KB, config pages moved).
- OTA reworked to staged install: staging on the SPI NOR, verify-then-copy; wire protocol unchanged.
- Negative coverage: tampered (CRC recomputed), wrong-key, unsigned, downgrade — host suite; forged-image boot rejection in simulation; the 50-case power-cut matrix re-run on the signed flow.
- Full fault-injection suite automated in Robot + host tests (section 4.2).
- telemetry_monitor: live PX4 SITL (SIH, headless) via pymavlink on 14540 + ULog replay via pyulog from logs.px4.io samples; shared internal record model; anomaly flags (stuck baro/gps via PX4 failure injection on the SITL side; gaps/stuck in replayed logs).
- Final measurement pass: fill the three closing numbers (section 6) and update resume bullets with real simulated numbers only.
- Acceptance: CI green end-to-end; README complete (section 7.2); measurements doc with all three numbers + method notes.

Total estimate: trial ~32-42h; Phase 1 ~55-65h; fits <=3h/day with slack for coursework weeks. Buffer rule: M5's MAVLink-C-encoder stretch is the first thing cut, never M3/M4.

## 4. Test strategy

### 4.1 Layers
1. **Host unit tests (Unity, C):** compensation math, ring buffer wrap/drop counting, record CRC/resync, flash_log recovery against the fault-injecting flash backend (this is where torn-write cases honestly live), bootloader header/config logic with a fake flash_if. Run natively, no Renode.
2. **Renode Robot suites:** boot banner, chip-ID probe, sampling output on UART, freeze detection, NACK handling, OTA happy path + rollback, cut-point recovery (reset at hook points). `renode-test`, `SetGlobalAdvanceImmediately true`, pinned Renode revision via `antmicro/renode-test-action`.
3. **SITL/log validation (Python, pytest as OUR wrapper — Renode does not provide pytest hooks):** telemetry_monitor against recorded MAVLink captures + downloaded .ulg files with known characteristics; golden-file assertions on parsed gaps/flags.

### 4.2 Fault-injection list (with honest venue for each)
| Fault | Venue | Expected behaviour |
|---|---|---|
| Sensor freeze (values stop changing) | Renode (stop property updates) | health_task flags stale within bound, fault record logged, no hang |
| Sensor absent / wrong address (NACK) | Renode (omit / move registration) | clean driver error, degraded mode, retry policy visible in log |
| Garbage / short reads | Renode via DummyI2CSlave on a test bus + host fake bus | driver rejects (CRC/range/ID checks), no corrupt record reaches the log |
| Bus lockup / stuck SDA, controller timeout | **Host unit tests only** (stock Renode has no SDA/SCL line model, no timeout model) + driver code review | timeout fires, 9-pulse recovery attempted, error counted — labelled host-tested, not Renode-tested |
| Power cut during logging | Host fault-injecting flash backend (torn writes) + Renode hook-point resets (atomic writes) | loss <= uncommitted tail; scan recovery; numbers reported per venue, never merged |
| Power cut during OTA update | Renode hook points (before/mid/after program, pre/post confirm) + host torn-config tests | rollback or valid new image; 0 bricks in N runs (simulated) |
| Corrupted image (bit flip, truncation) | Host-generated images via UART | CRC rejects, stays on old slot |
| Log region wraps / fills | Host + Renode long virtual run | oldest overwritten by design, wrap counter + gap visible to log_dump, no corruption of live records |
| Task stall (logger blocked) | Renode (test build with stall hook) | ring drop counter increments — loss is counted, never silent; health flags it |

### 4.3 PX4 SITL + public log validation
- SITL: SIH headless daemon in CI-optional job (not gating PRs — heavier); monitor connects on 14540, asserts heartbeat + named message rates; PX4 `failure baro stuck` / `failure gps off` (with SYS_FAILURE_EN=1) must be *observed* in the monitor's flags, not just ACKed.
- Public logs: pin 3-5 specific .ulg files from logs.px4.io (CC-BY) in `tests/data/` manifest with source URLs (downloaded by script, not committed if large); pyulog adapter extracts baro/gps/vehicle_status equivalents into the shared record model; assertions on known events in those logs.

## 5. Flash / power-loss honesty design (the section that keeps the resume bullet true)

5.1 What Renode gives us: atomic writes, no persistence across process exit, snapshot Save/Load. Claiming "survived power cuts" from Renode alone would be dishonest.
5.2 What we build ourselves: `flash_if` simulation backend implementing real flash rules — erase sets 0xFF per sector, program can only clear bits (AND semantics), and a **torn-write injector**: a program operation interrupted at byte k leaves bytes <k programmed, >=k erased/old, per a deterministic seed. This backend runs in host tests AND as an in-simulation mock flash region, so the *algorithms* (commit-last, ping-pong config, CRC + generation) are genuinely exercised against torn state.
5.3 Reporting rule: results are reported as two separate lines — (i) host fault-model: N/N recovery under torn writes at all offsets; (ii) Renode: N/N recovery under resets at M defined execution points with atomic writes. The resume bullet may only say "simulated mid-update power-cut injections" with the method one click away in README. Real-flash torn-write safety is explicitly listed as not proven (hardware validation = post-gate upgrade).

## 6. The three closing numbers (targets, to be replaced by measurements)
1. Sampling under load: sustained samples/s, sample-loss % (counted drops / total), task jitter p50/p99 (simulated, Renode virtual time, clock tree documented).
2. Power-cut logging: max records lost per cut + recovery time to logging again (simulated; split by venue per 5.3).
3. OTA: rollback success N/N across the defined cut-point set (simulated), zero bricks.
Plus wear note: erase cycles per simulated flight-hour on the log region (from wear counters) — supports a design-tradeoff paragraph, not a bullet unless strong.

## 7. GitHub repo proposal

### 7.1 Name: `drone-flight-recorder` (owner Terrywu0208)
Alternatives if taken/too plain: `flight-recorder-f4`, `fdr-stm32`. Title inside repo: "Fault-Tolerant Flight Data Recorder with Fail-Safe OTA Bootloader — STM32F4 / FreeRTOS, Renode-simulated".
Public from day 1 of M0 (trial code included; the gate decides continuation, not visibility). Licence: MIT. No code until central chat approves this plan.

### 7.2 Directory structure
```
drone-flight-recorder/
  README.md            (plain-language 1-page overview, architecture diagram, reading order, honesty box: what is simulated, what is not proven)
  PLAN.md              (this plan, once approved)
  docs/  architecture.md  modules/*.md (one short page per module: responsibility + interface)
         spikes.md  measurements/  fault-injection.md  tradeoffs.md
  firmware/
    bsp/ drivers/bme280/ drivers/flash_if/ core/{ring_buffer,record,flash_log,health}/
    boot/{bootloader,ota_agent}/ app/ linker/ (bootloader.ld, app_slotA.ld, app_slotB.ld)
  sim/   platforms/ (repl overlay) scripts/ (.resc) faults/ (python injectors) renode.version
  tools/ telemetry_monitor/ log_dump/ ota_push.py
  tests/ host/ renode/ data/ (log manifest)
  .github/workflows/ ci.yml
```
README reading order (required): overview -> architecture diagram -> how to run the demo (one .resc command) -> module map -> measurements -> honesty box -> fault-injection results.

### 7.3a P3 interface contract (added 2026-12-28, after P3's requirements list)
Full contract: `docs/interface-contract.md` v0.1. Decisions taken there:
fixed artefact paths (`build/bootloader.elf`, `build/app_a.elf`, `build/app_b.elf`,
`build/results.json`, `build/flash_image.bin`); Renode loading verb is **`load`**
(`sim/scripts/load.resc`, `load_firmware()`), **`reset` never reloads firmware** —
cut points use `soft_reset` inside one Renode process (flash state does not survive
a process restart in stock Renode, stated honestly in the contract); UART stage /
progress marker protocol + P1 marker list in `docs/uart-protocol.md`; concrete flash
layout in `docs/flash-layout.md`; write-progress checkpoints `WP_*` emitted on UART
and as hookable `checkpoint("NAME")` symbols; `make test-host` added alongside
`make ci` / `make faults`. Item 8 (BME280 platform) is research-concluded and
becomes live fact only when M0 spike S1 closes; both P1 and P3 take the live run
as ground truth.

### 7.3 CI plan + P3 interface
- GitHub-hosted CI per push: host Unity tests -> cross-build all three images (bootloader, slot A, slot B) with arm-none-eabi-gcc -> Renode Robot suites via antmicro/renode-test-action with pinned revision -> artefacts: Robot log.html + measurements summary.
- P3 interface (reserved now, built in P3): CI is callable headlessly (`make ci` = same steps locally), test results emitted as JUnit XML + a `results.json` summary, fault suite runnable as a standalone target (`make faults`), Renode version + tool versions pinned in one file P3's runner can read. Self-hosted runner arrives with P3; nothing in P1's CI may depend on Terry's laptop.

## 8. Risks & open questions
1. I2C model instability — **closed by S1** (pin 1.16.1 + F746/F7 controller). Residual risk: a forced future Renode upgrade could regress STM32F7_I2C; the S1 stress test in `sim/spikes/s1/` is the regression gate for any version change.
2. DMA circular mode may not behave — design does not depend on it (2.2 baseline is interrupt-driven); DMA becomes a measured comparison, not a load-bearing wall.
3. BME280 model lacks conversion timing/status — driver uses fixed delays per datasheet; noted in tradeoffs.md; do not claim timing fidelity.
4. GenericSpiFlash page-boundary divergence (issue #1190) — only matters if an external SPI flash is added; current design uses internal flash, and adding SPI flash is out of scope unless M3 finishes early.
5. Telemetry scope creep: a full C MAVLink encoder could eat M5. Default: telemetry_task emits framed records; the Python monitor speaks real MAVLink to PX4 and ULog to files. A minimal C MAVLink subset (HEARTBEAT + a few messages) is stretch-only.
6. Virtual-time jitter numbers will be challenged in interviews — mitigation is method transparency (clock tree, quanta, AdvanceImmediately setting all documented), not bigger claims.
7. Terry's <=3h/day competes with the AI Infra main line and coursework — Phase 1 has explicit cut order (7.3/C-MAVLink first, then SITL CI job, never M3/M4 depth).
8. Target naming — **resolved by S1 evidence (2026-12-29)**: the named target is STM32F746, because it is what actually runs (the F407/F446RE question is moot — the F4 I2C model cannot run this project at all). The F446RE overlay idea is dropped. If the Jan 19 gate buys a board, buy F7-class to stay aligned.

## 9. Resume-bullet mapping (from sim-plan section 4; [X] filled only from docs/measurements)
- Bullet 1 (hand-written BME280 I2C driver, bus-trace verified) <- M1 + Renode I2C transaction logs as the simulated bus trace.
- Bullet 2 (FreeRTOS pipeline, [X] samples/s, [X]% loss, jitter p99 [X] us) <- M2 baseline, re-measured M5.
- Bullet 3 (dual-slot bootloader, [N]/[N] simulated power-cut rollback) <- M4 + section 5.3 dual-venue reporting.
- Bullet 4 (fault suite + MAVLink monitor vs PX4 SITL + public logs) <- M5.
Each milestone PR updates the matching bullet draft in docs/measurements — bullets are never edited from memory.
