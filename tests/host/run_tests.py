#!/usr/bin/env python3
"""Run the Unity host-test binary and emit JUnit XML + counts as JSON.
Usage: run_tests.py <binary> <junit.xml> — exit code mirrors test result."""
import re, subprocess, sys, xml.etree.ElementTree as ET

binary, junit_path = sys.argv[1], sys.argv[2]
proc = subprocess.run([binary], capture_output=True, text=True)
sys.stdout.write(proc.stdout)
cases = []
for line in proc.stdout.splitlines():
    m = re.match(r".*?:\d+:(\w+):(PASS|FAIL)(?::(.*))?$", line)
    if m:
        cases.append((m.group(1), m.group(2), m.group(3) or ""))
suite = ET.Element("testsuite", name="host", tests=str(len(cases)),
                   failures=str(sum(1 for c in cases if c[1] == "FAIL")))
for name, status, msg in cases:
    case = ET.SubElement(suite, "testcase", name=name)
    if status == "FAIL":
        ET.SubElement(case, "failure", message=msg)
ET.ElementTree(suite).write(junit_path, xml_declaration=True, encoding="utf-8")
print(f"HOST_TESTS total={len(cases)} failures={sum(1 for c in cases if c[1]=='FAIL')}")
sys.exit(proc.returncode)
