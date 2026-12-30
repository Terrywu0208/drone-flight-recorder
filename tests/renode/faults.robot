*** Settings ***
Documentation     M5 fault-injection suite (PLAN section 4.2). Each case
...               states its venue honestly in its name/docs; host-only
...               rows of 4.2 live in the Unity suite, not here.
Resource          ../../build/paths.robot
Library           ota_lib.py

*** Keywords ***
Load Machine With Image
    [Arguments]    ${image}
    Execute Command          mach create
    Execute Command          machine LoadPlatformDescription @platforms/boards/f7_bme280.repl
    Execute Command          macro reset
    Execute Command          """
    Execute Command          sysbus LoadELF @${BUILD_DIR}/bootloader.elf
    Execute Command          """
    Execute Command          sysbus LoadELF @${BUILD_DIR}/bootloader.elf
    Execute Command          sysbus LoadBinary @${image} 0x08000000
    Create Terminal Tester   sysbus.usart2
    Start Emulation

*** Test Cases ***
Sensor Freeze Is Flagged Stale
    [Documentation]  Static property feed = a frozen sensor by the
    ...              project's definition (contract v0.4 ruling): the
    ...              stale fault must latch and be announced.
    Load Machine With Image  ${BUILD_DIR}/flash_image.bin
    Wait For Line On Uart    SAMPLE_LOOP_START    timeout=60
    Execute Command          sysbus.i2c1.bme280 Temperature 21.5
    Wait For Line On Uart    HEALTH FAULT sensor_stale    timeout=180

Sensor Absent Degrades Cleanly
    [Documentation]  No BME280 on the bus (CPU platform only): probe
    ...              fails with reason=nack, the app still starts its
    ...              tasks — degraded mode, no hang.
    Execute Command          mach create
    Execute Command          machine LoadPlatformDescription @platforms/cpus/stm32f746.repl
    Execute Command          sysbus LoadELF @${BUILD_DIR}/bootloader.elf
    Execute Command          sysbus LoadBinary @${BUILD_DIR}/flash_image.bin 0x08000000
    Create Terminal Tester   sysbus.usart2
    Start Emulation
    Wait For Line On Uart    SENSOR_PROBE_FAIL reason=nack    timeout=60
    Wait For Line On Uart    RTOS_START    timeout=60

Logger Stall Loses Samples Loudly
    [Documentation]  TEST_STALL_LOGGER build: the logger never drains;
    ...              the ring fills and the drop counter must climb —
    ...              loss is counted, never silent.
    Load Machine With Image  ${BUILD_DIR}/flash_image_stall.bin
    Wait For Line On Uart    SAMPLE_LOOP_START    timeout=60
    Wait For Line On Uart    STATS .*drops=[1-9]    timeout=240

Reset At Log Commit Keeps Committed Records
    [Documentation]  Reset lands right after a WP_LOG_POST_COMMIT:
    ...              the next boot's scan must recover records.
    Load Machine With Image  ${BUILD_DIR}/flash_image.bin
    Wait For Line On Uart    WP_LOG_POST_COMMIT    timeout=60
    Execute Command          machine Reset
    Wait For Line On Uart    LOG_READY gen=1 recovered=[1-9]    timeout=60

Ota With Bad Crc Is Rejected And Old Image Boots
    [Documentation]  Corrupted image pushed over UART (PLAN 4.2):
    ...              CRC rejects at verify; a reset boots the old slot.
    Load Machine With Image  ${BUILD_DIR}/flash_image.bin
    Wait For Line On Uart    SAMPLE_LOOP_START    timeout=60
    Load Ota Image           ${BUILD_DIR}/ota_image.bin
    ${begin}=                Get Begin Line Bad Crc
    Send Line Chars          ${begin}
    Wait For Line On Uart    OTA_BEGIN slot=B    timeout=60
    ${n}=                    Get Line Count
    FOR    ${i}    IN RANGE    ${n}
        ${line}=             Get Data Line    ${i}
        Send Line Chars      ${line}
    END
    Send Line Chars          OTA_END
    Wait For Line On Uart    OTA_VERIFY_FAIL reason=crc    timeout=60
    Execute Command          machine Reset
    Wait For Line On Uart    BOOT_JUMP slot=A    timeout=60

Reset During Ota Erase Keeps Old Image
    [Documentation]  Power cut at WP_OTA_PRE_ERASE (PLAN 4.2 cut
    ...              point): nothing was programmed, the old image
    ...              must boot.
    Load Machine With Image  ${BUILD_DIR}/flash_image.bin
    Wait For Line On Uart    SAMPLE_LOOP_START    timeout=60
    Load Ota Image           ${BUILD_DIR}/ota_image.bin
    ${begin}=                Get Begin Line
    Send Line Chars          ${begin}
    Wait For Line On Uart    WP_OTA_PRE_ERASE    timeout=60
    Execute Command          machine Reset
    Wait For Line On Uart    BOOT_JUMP slot=A    timeout=60
    Wait For Line On Uart    APP_START slot=A    timeout=60
