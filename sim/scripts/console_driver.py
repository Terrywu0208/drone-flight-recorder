#!/usr/bin/env python3
"""console_driver.py — drive a Renode console session deterministically.

Replaces sleep-based shell feeders: each step either sends a monitor
command or WAITS for a regex to appear in the UART log file, so runs
do not depend on how fast the sandbox happens to execute the guest.

Usage:
  console_driver.py --renode PATH --image build/flash_image_x.bin \
      --log /tmp/uart.log --steps "wait:IMAGE_CONFIRMED:30,cmd:pause,..."

Steps (comma-separated):
  wait:<regex>:<timeout_s>   poll the UART log until the regex matches
  cmd:<text>                 send a monitor command (text may contain spaces)
  sleep:<seconds>            wait without sending anything
Exit code 0 when all steps complete; 3 on a wait timeout (log tail is
printed to stderr).
"""
import argparse, re, subprocess, sys, time, os

def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--renode", required=True)
    ap.add_argument("--image", required=True)
    ap.add_argument("--log", required=True)
    ap.add_argument("--steps", required=True)
    a = ap.parse_args()

    if os.path.exists(a.log):
        os.unlink(a.log)
    proc = subprocess.Popen([a.renode, "--console", "--disable-xwt"],
                            stdin=subprocess.PIPE, stdout=subprocess.DEVNULL,
                            stderr=subprocess.DEVNULL, text=True)
    def send(line: str) -> None:
        proc.stdin.write(line + "\n"); proc.stdin.flush()

    send("mach create")
    send("machine LoadPlatformDescription @platforms/boards/f7_bme280.repl")
    send("macro reset")
    send('"""')
    send("    sysbus LoadELF @./build/bootloader.elf")
    send('"""')
    send("sysbus LoadELF @./build/bootloader.elf")
    send(f"sysbus LoadBinary @{a.image} 0x08000000")
    send(f"sysbus.usart2 CreateFileBackend @{a.log} true")
    send("start")

    def log_text() -> str:
        try:
            with open(a.log, errors="ignore") as f:
                return f.read()
        except FileNotFoundError:
            return ""

    for step in a.steps.split(","):
        if step.startswith("wait:"):
            _, pattern, timeout = step.split(":", 2)
            deadline = time.time() + float(timeout)
            rx = re.compile(pattern)
            while time.time() < deadline:
                if rx.search(log_text()):
                    break
                time.sleep(0.25)
            else:
                print(f"TIMEOUT waiting for /{pattern}/; log tail:", file=sys.stderr)
                print("\n".join(log_text().splitlines()[-15:]), file=sys.stderr)
                proc.kill()
                return 3
        elif step.startswith("cmd:"):
            send(step[4:])
        elif step.startswith("sleep:"):
            time.sleep(float(step[6:]))
        else:
            print(f"bad step: {step}", file=sys.stderr)
            proc.kill()
            return 2
    try:
        send("quit")
        proc.wait(timeout=10)
    except Exception:
        proc.kill()
    return 0

if __name__ == "__main__":
    sys.exit(main())
