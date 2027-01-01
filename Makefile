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

CFLAGS := -mcpu=cortex-m7 -mthumb -mfpu=fpv5-d16 -mfloat-abi=hard -O1 -g -Wall -Wextra -std=c11 \
          -Ifirmware/include -Ifirmware/bsp -Ifirmware/core \
          -Ifirmware/drivers/bme280 -Ifirmware/drivers/flash_if -Ifirmware/drivers/spi_nor -Ifirmware/third_party/ed25519 -ffunction-sections -fdata-sections
LDFLAGS := -nostdlib -Wl,--gc-sections

CORE_SRC := firmware/core/ring_buffer.c firmware/core/crc.c firmware/core/record.c firmware/core/health.c firmware/core/jitter.c firmware/core/flash_log.c firmware/core/boot_config.c firmware/core/ota_core.c firmware/core/sha256.c firmware/core/image_auth.c
BSP_SRC  := firmware/bsp/console.c firmware/bsp/i2c.c firmware/bsp/spi.c firmware/bsp/string_min.c firmware/bsp/timebase.c firmware/bsp/fault.c
NOR_SRC  := firmware/drivers/spi_nor/spi_nor.c firmware/drivers/spi_nor/spi_nor_spi.c
ED25519_SRC := firmware/third_party/ed25519/verify.c firmware/third_party/ed25519/ge.c firmware/third_party/ed25519/fe.c firmware/third_party/ed25519/sc.c firmware/third_party/ed25519/sha512.c
RTOS_SRC := firmware/third_party/freertos/tasks.c firmware/third_party/freertos/queue.c \
            firmware/third_party/freertos/list.c firmware/third_party/freertos/portable/GCC_ARM_CM7/port.c \
            firmware/third_party/freertos/portable/MemMang/heap_4.c
RTOS_INC := -Ifirmware/third_party/freertos/include -Ifirmware/third_party/freertos/portable/GCC_ARM_CM7 -Ifirmware/app
APP_STARTUP := firmware/bsp/startup_app.s
STARTUP  := firmware/bsp/startup.s

RENODE_TEST ?= renode-test
RENODE_HOME ?= $(shell dirname $(RENODE_TEST))
PINNED_RENODE := $(shell head -1 sim/renode.version)

.PHONY: all ci test-host faults clean smoke sim-install verify-recovery verify-boot-flow test-image
all: $(BUILD)/flash_image.bin

# ---- cross build ------------------------------------------------------------
$(BUILD):
	mkdir -p $(BUILD)

$(BUILD)/bootloader.elf: firmware/boot/bootloader.c $(CORE_SRC) firmware/bsp/console.c firmware/drivers/flash_if/flash_if.c $(STARTUP) firmware/linker/bootloader.ld | $(BUILD)
	$(CC) $(CFLAGS) -DBUILD_ID_STR='"$(BUILD_ID_STR)"' -Ifirmware/drivers/flash_if -T firmware/linker/bootloader.ld $(LDFLAGS) -o $@ firmware/boot/bootloader.c firmware/core/crc.c firmware/core/boot_config.c firmware/core/ota_core.c firmware/core/sha256.c firmware/core/image_auth.c firmware/drivers/flash_if/flash_if.c firmware/bsp/console.c firmware/bsp/string_min.c $(ED25519_SRC) $(STARTUP) -lgcc

$(BUILD)/app_a.elf: firmware/app/main.c $(CORE_SRC) $(BSP_SRC) $(RTOS_SRC) firmware/app/FreeRTOSConfig.h firmware/drivers/bme280/bme280.c firmware/drivers/bme280/bme280_i2c.c firmware/drivers/flash_if/flash_if.c $(NOR_SRC) $(APP_STARTUP) firmware/linker/app_slotA.ld | $(BUILD)
	$(CC) $(CFLAGS) $(RTOS_INC) -DAPP_SLOT_CHAR="'A'" -T firmware/linker/app_slotA.ld $(LDFLAGS) -o $@ firmware/app/main.c firmware/app/ota_agent.c $(CORE_SRC) $(BSP_SRC) $(RTOS_SRC) firmware/drivers/bme280/bme280.c firmware/drivers/bme280/bme280_i2c.c firmware/drivers/flash_if/flash_if.c $(NOR_SRC) $(ED25519_SRC) $(APP_STARTUP) -lgcc

$(BUILD)/app_b.elf: firmware/app/main.c $(CORE_SRC) $(BSP_SRC) $(RTOS_SRC) firmware/app/FreeRTOSConfig.h firmware/drivers/bme280/bme280.c firmware/drivers/bme280/bme280_i2c.c firmware/drivers/flash_if/flash_if.c $(NOR_SRC) $(APP_STARTUP) firmware/linker/app_slotB.ld | $(BUILD)
	$(CC) $(CFLAGS) $(RTOS_INC) -DAPP_SLOT_CHAR="'B'" -T firmware/linker/app_slotB.ld $(LDFLAGS) -o $@ firmware/app/main.c firmware/app/ota_agent.c $(CORE_SRC) $(BSP_SRC) $(RTOS_SRC) firmware/drivers/bme280/bme280.c firmware/drivers/bme280/bme280_i2c.c firmware/drivers/flash_if/flash_if.c $(NOR_SRC) $(ED25519_SRC) $(APP_STARTUP) -lgcc

$(BUILD)/%.bin: $(BUILD)/%.elf
	$(OBJCOPY) -O binary $< $@

$(BUILD)/app_b_noconfirm.elf: firmware/app/main.c $(CORE_SRC) $(BSP_SRC) $(RTOS_SRC) firmware/app/FreeRTOSConfig.h firmware/drivers/bme280/bme280.c firmware/drivers/bme280/bme280_i2c.c firmware/drivers/flash_if/flash_if.c $(NOR_SRC) $(APP_STARTUP) firmware/linker/app_slotB.ld | $(BUILD)
	$(CC) $(CFLAGS) $(RTOS_INC) -DAPP_SLOT_CHAR=\"'B'\" -DAPP_NO_CONFIRM -T firmware/linker/app_slotB.ld $(LDFLAGS) -o $@ firmware/app/main.c firmware/app/ota_agent.c $(CORE_SRC) $(BSP_SRC) $(RTOS_SRC) firmware/drivers/bme280/bme280.c firmware/drivers/bme280/bme280_i2c.c firmware/drivers/flash_if/flash_if.c $(NOR_SRC) $(ED25519_SRC) $(APP_STARTUP) -lgcc

$(BUILD)/ota_test_app.elf: tools/ota_test_app/main.c tools/ota_test_app/startup.s tools/ota_test_app/slotb.ld firmware/core/crc.c firmware/core/boot_config.c firmware/drivers/flash_if/flash_if.c firmware/bsp/console.c firmware/bsp/string_min.c | $(BUILD)
	$(CC) $(CFLAGS) -Ifirmware/drivers/flash_if -T tools/ota_test_app/slotb.ld $(LDFLAGS) -o $@ tools/ota_test_app/main.c tools/ota_test_app/startup.s firmware/core/crc.c firmware/core/boot_config.c firmware/drivers/flash_if/flash_if.c firmware/bsp/console.c firmware/bsp/string_min.c -lgcc

$(BUILD)/ota_test_app.body.bin: $(BUILD)/ota_test_app.elf
	$(OBJCOPY) -O binary $< $@

$(BUILD)/ota_image.bin: $(BUILD)/ota_test_app.body.bin tools/make_ota_image.py tools/pack_image.py
	$(PYTHON) tools/make_ota_image.py $(BUILD)/ota_test_app.body.bin $@

$(BUILD)/app_b_noconfirm.body.bin: $(BUILD)/app_b_noconfirm.elf
	$(OBJCOPY) -O binary $< $@

$(BUILD)/app_a.body.bin: $(BUILD)/app_a.elf
	$(OBJCOPY) -O binary $< $@
$(BUILD)/app_b.body.bin: $(BUILD)/app_b.elf
	$(OBJCOPY) -O binary $< $@

$(BUILD)/app_stall.elf: firmware/app/main.c $(CORE_SRC) $(BSP_SRC) $(RTOS_SRC) firmware/app/FreeRTOSConfig.h firmware/drivers/bme280/bme280.c firmware/drivers/bme280/bme280_i2c.c firmware/drivers/flash_if/flash_if.c $(NOR_SRC) $(APP_STARTUP) firmware/linker/app_slotA.ld | $(BUILD)
	$(CC) $(CFLAGS) $(RTOS_INC) -DAPP_SLOT_CHAR=\"'A'\" -DTEST_STALL_LOGGER -T firmware/linker/app_slotA.ld $(LDFLAGS) -o $@ firmware/app/main.c firmware/app/ota_agent.c $(CORE_SRC) $(BSP_SRC) $(RTOS_SRC) firmware/drivers/bme280/bme280.c firmware/drivers/bme280/bme280_i2c.c firmware/drivers/flash_if/flash_if.c $(NOR_SRC) $(ED25519_SRC) $(APP_STARTUP) -lgcc

$(BUILD)/app_stall.body.bin: $(BUILD)/app_stall.elf
	$(OBJCOPY) -O binary $< $@

$(BUILD)/flash_image_stall.bin: $(BUILD)/bootloader.bin $(BUILD)/app_stall.body.bin $(BUILD)/app_b.body.bin tools/pack_image.py
	$(PYTHON) tools/pack_image.py --build-dir $(BUILD) --version $(VERSION) --app-a-body $(BUILD)/app_stall.body.bin --out $(BUILD)/flash_image_stall.bin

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
                 tests/host/test_bme280.c tests/host/test_health_jitter.c tests/host/test_spi_nor.c tests/host/test_sha256.c tests/host/unity/unity.c \
                 $(CORE_SRC) firmware/drivers/bme280/bme280.c \
                 tests/host/test_flash.c tests/host/test_boot_config.c tests/host/test_ota.c firmware/drivers/flash_if/flash_if.c firmware/drivers/spi_nor/spi_nor.c $(ED25519_SRC) firmware/third_party/ed25519/sign.c firmware/third_party/ed25519/keypair.c firmware/third_party/ed25519/seed.c
$(BUILD)/host_tests: $(HOST_TEST_SRC) | $(BUILD)
	$(HOSTCC) -std=c11 -Wall -Wextra -Itests/host/unity -Ifirmware/include -Ifirmware/core -Ifirmware/drivers/bme280 -Ifirmware/drivers/flash_if -Ifirmware/drivers/spi_nor -Ifirmware/third_party/ed25519 -Ifirmware/core -DFLASH_IF_HOST -o $@ $(HOST_TEST_SRC)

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

smoke: $(BUILD)/flash_image.bin $(BUILD)/flash_image_corrupt_a_body.bin $(BUILD)/flash_image_corrupt_a_magic.bin $(BUILD)/ota_image.bin sim-install
	@printf '*** Variables ***\n$${BUILD_DIR}    %s\n' "$(abspath $(BUILD))" > $(BUILD)/paths.robot
	mkdir -p $(BUILD)/robot
	cd $(BUILD)/robot && $(RENODE_TEST) ../../tests/renode/smoke.robot ../../tests/renode/rollback.robot ../../tests/renode/ota.robot ../../tests/renode/faults.robot

# ---- ci -----------------------------------------------------------------------
ci: test-host all smoke verify-recovery verify-boot-flow
	$(PYTHON) tools/results_json.py --build-dir $(BUILD) --renode-version $(PINNED_RENODE) --version $(VERSION)
	@echo "make ci: OK (host tests + build + Renode smoke; see $(BUILD)/results.json)"

faults: test-host $(BUILD)/flash_image.bin $(BUILD)/flash_image_stall.bin $(BUILD)/ota_image.bin sim-install
	@printf '*** Variables ***\n$${BUILD_DIR}    %s\n' "$(abspath $(BUILD))" > $(BUILD)/paths.robot
	mkdir -p $(BUILD)/robot
	cd $(BUILD)/robot && $(RENODE_TEST) ../../tests/renode/faults.robot

clean:
	rm -rf $(BUILD)

RENODE ?= $(dir $(RENODE_TEST))renode
verify-recovery: $(BUILD)/flash_image.bin sim-install
	RENODE=$(RENODE) sh sim/scripts/verify_log_recovery.sh

$(BUILD)/log_image_gen: tools/log_image_gen.c firmware/core/flash_log.c firmware/core/boot_config.c firmware/core/ota_core.c firmware/core/sha256.c firmware/core/image_auth.c firmware/core/record.c firmware/core/crc.c firmware/drivers/flash_if/flash_if.c $(ED25519_SRC) | $(BUILD)
	$(HOSTCC) -std=c11 -Wall -Wextra -DFLASH_IF_HOST -Ifirmware/include -Ifirmware/core -Ifirmware/drivers/flash_if -Ifirmware/third_party/ed25519 -o $@ $^

test-image: $(BUILD)/log_image_gen
	$(BUILD)/log_image_gen $(BUILD)/test_flash_image.bin
	$(PYTHON) tools/log_dump.py $(BUILD)/test_flash_image.bin

verify-boot-flow: $(BUILD)/flash_image.bin $(BUILD)/app_b_noconfirm.body.bin sim-install
	$(PYTHON) tools/pack_image.py --build-dir $(BUILD) --version $(VERSION) --pending B --out $(BUILD)/flash_image_pending_b.bin
	$(PYTHON) tools/pack_image.py --build-dir $(BUILD) --version $(VERSION) --pending B --app-b-body $(BUILD)/app_b_noconfirm.body.bin --out $(BUILD)/flash_image_pending_b_noconfirm.bin
	RENODE=$(RENODE) sh sim/scripts/verify_boot_flow.sh
