#!/bin/sh
# verify_log_recovery.sh — M3 acceptance, scripted console run:
# boot, log for ~14 s, `machine Reset` (flash persists, CPU re-vectors
# via the reset macro in load.resc), boot again and require LOG_READY
# to report recovered records from before the reset.
# Usage: RENODE=<path to renode binary> sh sim/scripts/verify_log_recovery.sh
set -e
RENODE=${RENODE:-renode}
LOG=$(mktemp /tmp/dfr_uart.XXXXXX)
RESC=$(mktemp /tmp/dfr_load.XXXXXX)
{
    echo 'include @sim/scripts/load.resc'
    echo "sysbus.usart2 CreateFileBackend @$LOG true"
    echo 'start'
} > "$RESC"
( cat "$RESC"; sleep 14; echo "pause"; sleep 1; echo "machine Reset"; sleep 1; echo "start"; sleep 10; echo quit ) \
    | timeout 60 "$RENODE" --console --disable-xwt >/dev/null 2>&1 || true
grep -q "LOG_READY gen=1 recovered=0" "$LOG" || { echo "FAIL: first boot did not start with an empty log"; cat "$LOG"; exit 1; }
RECOVERED=$(grep -o "LOG_READY gen=1 recovered=[0-9]*" "$LOG" | tail -1 | grep -o "[0-9]*$")
[ -n "$RECOVERED" ] && [ "$RECOVERED" -gt 0 ] || { echo "FAIL: second boot recovered nothing"; cat "$LOG"; exit 1; }
echo "PASS: second boot recovered $RECOVERED records written before the reset"
grep "STATS" "$LOG" | tail -1
