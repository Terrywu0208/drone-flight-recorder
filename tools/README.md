# tools/

Host-side Python only: `telemetry_monitor/` (live MAVLink via pymavlink +
ULog replay via pyulog, one internal record model) and `log_dump/`
(flash-log image parser/verifier), plus `ota_push.py` (arrives with M4).
No Rust in this project; no firmware logic lives here.
