*** Settings ***
Resource          ../../build/paths.robot

*** Test Cases ***
Corrupt Active Image Body Falls Back To Other Slot
    Execute Command          mach create "corrupt-body"
    Execute Command          machine LoadPlatformDescription @platforms/boards/f7_bme280.repl
    Execute Command          sysbus LoadELF @${BUILD_DIR}/bootloader.elf
    Execute Command          sysbus LoadBinary @${BUILD_DIR}/flash_image_corrupt_a_body.bin 0x08000000
    Create Terminal Tester   sysbus.usart2
    Start Emulation
    Wait For Line On Uart    [STAGE] BOOT_ROLLBACK from=A to=B reason=bad_crc    timeout=30
    Wait For Line On Uart    [STAGE] BOOT_JUMP slot=B    timeout=30
    Wait For Line On Uart    [STAGE] APP_START slot=B version=0.1.0    timeout=30

Corrupt Active Image Magic Falls Back With Bad Header Reason
    Execute Command          mach create "corrupt-magic"
    Execute Command          machine LoadPlatformDescription @platforms/boards/f7_bme280.repl
    Execute Command          sysbus LoadELF @${BUILD_DIR}/bootloader.elf
    Execute Command          sysbus LoadBinary @${BUILD_DIR}/flash_image_corrupt_a_magic.bin 0x08000000
    Create Terminal Tester   sysbus.usart2
    Start Emulation
    Wait For Line On Uart    [STAGE] BOOT_ROLLBACK from=A to=B reason=bad_header    timeout=30
    Wait For Line On Uart    [STAGE] BOOT_JUMP slot=B    timeout=30
    Wait For Line On Uart    [STAGE] APP_START slot=B version=0.1.0    timeout=30
