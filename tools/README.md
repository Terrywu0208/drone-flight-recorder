# tools/

Host-side Python only: `telemetry_monitor/` (live MAVLink via pymavlink +
ULog replay via pyulog, one internal record model) and `log_dump/`
(flash-log image parser/verifier), plus `ota_push.py` (the host side of the OTA wire protocol).
No Rust in this project; no firmware logic lives here.
