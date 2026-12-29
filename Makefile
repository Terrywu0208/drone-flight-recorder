# drone-flight-recorder — interface contract with P3 (docs/interface-contract.md):
#   make ci        host unit tests -> cross-build all images -> Renode smoke
#                  suite -> build/results.json (+ JUnit XML in build/).
#   make test-host host unit tests only.
#   make faults    full fault-injection suite (arrives with M5; fails loudly
#                  until then — targets never fake success).
#
# Toolchain: arm-none-eabi-gcc on PATH (CROSS prefix overridable).
# Renode: RENODE_TEST env var points at the renode-test executable; the
# version must match sim/renode.version (checked in ci).

CROSS    ?= arm-none-eabi-
CC       := $(CROSS)gcc
OBJCOPY  := $(CROSS)objcopy
HOSTCC   ?= cc
PYTHON   ?= python3
BUILD    := build
VERSION  := 0.1.0
BUILD_ID_STR ?= $(shell git rev-parse --short HEAD 2>/dev/null || echo dev)

CFLAGS := -mcpu=cortex-m7 -mthumb -O1 -g -Wall -Wextra -std=c11 \
          -Ifirmware/include -Ifirmware/bsp -Ifirmware/core \
          -Ifirmware/drivers/bme280 -ffunction-sections -fdata-sections
LDFLAGS := -nostdlib -Wl,--gc-sections

CORE_SRC := firmware/core/ring_buffer.c firmware/core/crc.c firmware/core/record.c
BSP_SRC  := firmware/bsp/console.c firmware/bsp/i2c.c firmware/bsp/string_min.c
STARTUP  := firmware/bsp/startup.s

RENODE_TEST ?= renode-test
RENODE_HOME ?= $(shell dirname $(RENODE_TEST))
PINNED_RENODE := $(shell head -1 sim/renode.version)

.PHONY: all ci test-host faults clean smoke sim-install
all: $(BUILD)/flash_image.bin

# ---- cross build ------------------------------------------------------------
$(BUILD):
	mkdir -p $(BUILD)

$(BUILD)/bootloader.elf: firmware/boot/bootloader.c $(CORE_SRC) firmware/bsp/console.c $(STARTUP) firmware/linker/bootloader.ld | $(BUILD)
	$(CC) $(CFLAGS) -DBUILD_ID_STR='"$(BUILD_ID_STR)"' -T firmware/linker/bootloader.ld $(LDFLAGS) -o $@ firmware/boot/bootloader.c firmware/core/crc.c firmware/bsp/console.c firmware/bsp/string_min.c $(STARTUP) -lgcc

$(BUILD)/app_a.elf: firmware/app/main.c $(CORE_SRC) $(BSP_SRC) firmware/drivers/bme280/bme280.c firmware/drivers/bme280/bme280_i2c.c $(STARTUP) firmware/linker/app_slotA.ld | $(BUILD)
	$(CC) $(CFLAGS) -DAPP_SLOT_CHAR="'A'" -T firmware/linker/app_slotA.ld $(LDFLAGS) -o $@ firmware/app/main.c $(CORE_SRC) $(BSP_SRC) firmware/drivers/bme280/bme280.c firmware/drivers/bme280/bme280_i2c.c $(STARTUP) -lgcc

$(BUILD)/app_b.elf: firmware/app/main.c $(CORE_SRC) $(BSP_SRC) firmware/drivers/bme280/bme280.c firmware/drivers/bme280/bme280_i2c.c $(STARTUP) firmware/linker/app_slotB.ld | $(BUILD)
	$(CC) $(CFLAGS) -DAPP_SLOT_CHAR="'B'" -T firmware/linker/app_slotB.ld $(LDFLAGS) -o $@ firmware/app/main.c $(CORE_SRC) $(BSP_SRC) firmware/drivers/bme280/bme280.c firmware/drivers/bme280/bme280_i2c.c $(STARTUP) -lgcc

$(BUILD)/%.bin: $(BUILD)/%.elf
	$(OBJCOPY) -O binary $< $@

$(BUILD)/app_a.body.bin: $(BUILD)/app_a.elf
	$(OBJCOPY) -O binary $< $@
$(BUILD)/app_b.body.bin: $(BUILD)/app_b.elf
	$(OBJCOPY) -O binary $< $@

$(BUILD)/flash_image.bin: $(BUILD)/bootloader.bin $(BUILD)/app_a.body.bin $(BUILD)/app_b.body.bin tools/pack_image.py
	$(PYTHON) tools/pack_image.py --build-dir $(BUILD) --version $(VERSION)

# Corrupt-image regression fixtures (tests/renode/rollback.robot)
$(BUILD)/flash_image_corrupt_a_body.bin: $(BUILD)/flash_image.bin tools/corrupt_image.py
	$(PYTHON) tools/corrupt_image.py $< $@ A body
$(BUILD)/flash_image_corrupt_a_magic.bin: $(BUILD)/flash_image.bin tools/corrupt_image.py
	$(PYTHON) tools/corrupt_image.py $< $@ A magic

# ---- host unit tests ---------------------------------------------------------
HOST_TEST_SRC := tests/host/test_main.c tests/host/test_ring_buffer.c \
                 tests/host/test_crc.c tests/host/test_record.c \
                 tests/host/test_bme280.c tests/host/unity/unity.c \
                 $(CORE_SRC) firmware/drivers/bme280/bme280.c
$(BUILD)/host_tests: $(HOST_TEST_SRC) | $(BUILD)
	$(HOSTCC) -std=c11 -Wall -Wextra -Itests/host/unity -Ifirmware/include -Ifirmware/core -Ifirmware/drivers/bme280 -o $@ $(HOST_TEST_SRC)

test-host: $(BUILD)/host_tests
	$(PYTHON) tests/host/run_tests.py $(BUILD)/host_tests $(BUILD)/test-results.xml

# ---- Renode smoke suite -------------------------------------------------------
# Runs the full boot chain (bootloader -> app) on the pinned platform and
# asserts the contract marker sequence. Writes build/paths.robot with the
# absolute artefact paths for the suite.
# Install the repo's platform overlays into the Renode tree (the cpu overlay
# must land in platforms/cpus/, the board overlay in platforms/boards/).
sim-install:
	cp sim/platforms/stm32f746_nosd.repl $(RENODE_HOME)/platforms/cpus/
	cp sim/platforms/f7_bme280.repl $(RENODE_HOME)/platforms/boards/

smoke: $(BUILD)/flash_image.bin $(BUILD)/flash_image_corrupt_a_body.bin $(BUILD)/flash_image_corrupt_a_magic.bin sim-install
	@printf '*** Variables ***\n$${BUILD_DIR}    %s\n' "$(abspath $(BUILD))" > $(BUILD)/paths.robot
	mkdir -p $(BUILD)/robot
	cd $(BUILD)/robot && $(RENODE_TEST) ../../tests/renode/smoke.robot ../../tests/renode/rollback.robot

# ---- ci -----------------------------------------------------------------------
ci: test-host all smoke
	$(PYTHON) tools/results_json.py --build-dir $(BUILD) --renode-version $(PINNED_RENODE) --version $(VERSION)
	@echo "make ci: OK (host tests + build + Renode smoke; see $(BUILD)/results.json)"

faults:
	@echo "make faults: not implemented yet (fault suite lands in M5)" >&2
	@exit 1

clean:
	rm -rf $(BUILD)
