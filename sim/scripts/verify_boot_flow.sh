#!/bin/sh
# verify_boot_flow.sh — M4 acceptance (bootloader write side).
# Two fixture flash images with pending=B, driven by console_driver.py
# (marker waits, not sleeps — sandbox execution speed varies):
#   Phase 1 (confirm): the normal B image confirms itself on first
#     boot; after a reset the config must read active=B pending=none.
#   Phase 2 (rollback): the -DAPP_NO_CONFIRM B image never confirms;
#     boots 1..3 consume boot_count, boot 4 must emit
#     BOOT_ROLLBACK reason=unconfirmed and jump to A.
# Usage: RENODE=<path to renode binary> sh sim/scripts/verify_boot_flow.sh
set -e
RENODE=${RENODE:-renode}
PY=${PYTHON:-python3}
L1=$(mktemp /tmp/dfr_p1.XXXXXX)
"$PY" sim/scripts/console_driver.py --renode "$RENODE" \
    --image ./build/flash_image_pending_b.bin --log "$L1" \
    --steps "wait:IMAGE_CONFIRMED slot=B:40,cmd:pause,sleep:1,cmd:machine Reset,sleep:1,cmd:start,wait:BOOT_CONFIG gen=3 active=B pending=none:40,sleep:1" \
    || { echo "FAIL(confirm)"; cat "$L1"; exit 1; }
echo "PASS(confirm): pending B confirmed, promoted, persisted across reset"

L2=$(mktemp /tmp/dfr_p2.XXXXXX)
"$PY" sim/scripts/console_driver.py --renode "$RENODE" \
    --image ./build/flash_image_pending_b_noconfirm.bin --log "$L2" \
    --steps "wait:BOOT_JUMP slot=B:40,cmd:pause,sleep:1,cmd:machine Reset,sleep:1,cmd:start,wait:boot_count=2:40,cmd:pause,sleep:1,cmd:machine Reset,sleep:1,cmd:start,wait:boot_count=3:40,cmd:pause,sleep:1,cmd:machine Reset,sleep:1,cmd:start,wait:BOOT_ROLLBACK from=B to=A reason=unconfirmed:40,wait:BOOT_JUMP slot=A:10,sleep:1" \
    || { echo "FAIL(rollback)"; cat "$L2"; exit 1; }
[ "$(grep -c 'BOOT_JUMP slot=B' "$L2")" -eq 3 ] || { echo "FAIL(rollback): expected exactly 3 tries of B"; grep BOOT_JUMP "$L2"; exit 1; }
echo "PASS(rollback): 3 unconfirmed boots of B, then rollback to A"
