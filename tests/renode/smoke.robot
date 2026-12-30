*** Settings ***
Resource          ../../build/paths.robot

*** Test Cases ***
Boot Chain Emits Contract Markers In Order
    Execute Command          mach create
    Execute Command          machine LoadPlatformDescription @platforms/boards/f7_bme280.repl
    Execute Command          sysbus LoadELF @${BUILD_DIR}/bootloader.elf
    Execute Command          sysbus LoadBinary @${BUILD_DIR}/flash_image.bin 0x08000000
    Create Terminal Tester   sysbus.usart2
    Start Emulation
    Wait For Line On Uart    [STAGE] BOOT_START    timeout=30
    Wait For Line On Uart    [STAGE] BOOT_CONFIG gen=1 active=A pending=none boot_count=0    timeout=30
    Wait For Line On Uart    [STAGE] BOOT_JUMP slot=A    timeout=30
    Wait For Line On Uart    [STAGE] APP_START slot=A version=0.1.0    timeout=30
    Wait For Line On Uart    [STAGE] SENSOR_PROBE_OK id=0x60    timeout=30
    Wait For Line On Uart    [STAGE] RTOS_START    timeout=30
    Wait For Line On Uart    [STAGE] SAMPLE_LOOP_START rate_hz=50    timeout=30
