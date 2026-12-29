# Interface contract with P3 — see docs/interface-contract.md:
#   make ci        — host unit tests, cross-build all images, Renode Robot suites;
#                    emits JUnit XML + build/results.json. Per-milestone.
#   make test-host — host unit tests only (arrives with M1).
#   make faults    — run the full fault-injection suite standalone (M5).
# Targets below fail loudly until their milestone lands; they never fake success.

.PHONY: ci faults test-host help
help:
	@echo "drone-flight-recorder — see README.md and PLAN.md"
	@echo "  make ci        (arrives with M2/M3)  host tests + build + Renode suites"
	@echo "  make test-host (arrives with M1)     host unit tests only"
	@echo "  make faults    (arrives with M5)     fault-injection suite"

ci:
	@echo "make ci: not implemented yet (host tests land in M1, Renode suites in M2)" >&2
	@exit 1

test-host:
	@echo "make test-host: not implemented yet (Unity host tests land in M1)" >&2
	@exit 1

faults:
	@echo "make faults: not implemented yet (fault suite lands in M5)" >&2
	@exit 1
