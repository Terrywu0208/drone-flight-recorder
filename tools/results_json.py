#!/usr/bin/env python3
"""Emit build/results.json (interface contract section 2):
sha256 + size of every artefact, host-test counts (from the JUnit file),
the Renode smoke result (from Robot's output.xml), and the pinned versions."""
import argparse, hashlib, json, os, sys
import xml.etree.ElementTree as ET

ARTEFACTS = ["bootloader.elf", "bootloader.bin", "app_a.elf", "app_a.bin",
             "app_b.elf", "app_b.bin", "flash_image.bin"]

def sha256(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        h.update(f.read())
    return h.hexdigest()

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--build-dir", default="build")
    ap.add_argument("--renode-version", required=True)
    ap.add_argument("--version", required=True)
    a = ap.parse_args()
    bd = a.build_dir.rstrip("/")
    out = {"version": a.version, "renode_version": a.renode_version,
           "artefacts": {}, "host_tests": {}, "renode_smoke": {}}
    for name in ARTEFACTS:
        p = os.path.join(bd, name)
        out["artefacts"][name] = {"sha256": sha256(p), "size": os.path.getsize(p)}
    junit = ET.parse(os.path.join(bd, "test-results.xml")).getroot()
    out["host_tests"] = {"total": int(junit.get("tests")),
                         "failures": int(junit.get("failures"))}
    robot_xml = os.path.join(bd, "robot", "robot_output.xml")
    total = passed = 0
    for test in ET.parse(robot_xml).iter("test"):
        status = test.find("status")
        if status is not None and status.get("status") in ("PASS", "FAIL"):
            total += 1
            passed += status.get("status") == "PASS"
    out["renode_smoke"] = {"total": total, "passed": passed}
    with open(os.path.join(bd, "results.json"), "w") as f:
        json.dump(out, f, indent=2)
    print(f"results.json: host {out['host_tests']}, smoke {out['renode_smoke']}")
    if out["host_tests"]["failures"] or passed != total:
        sys.exit(1)

if __name__ == "__main__":
    main()
