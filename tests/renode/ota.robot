*** Settings ***
Resource          ../../build/paths.robot
Library           ota_lib.py

*** Test Cases ***
Ota Update Over Uart Confirms And Boots
    Execute Command          mach create
    Execute Command          machine LoadPlatformDescription @platforms/boards/f7_bme280.repl
    Execute Command          macro reset
    Execute Command          """
    Execute Command          sysbus LoadELF @${BUILD_DIR}/bootloader.elf
    Execute Command          """
    Execute Command          sysbus LoadELF @${BUILD_DIR}/bootloader.elf
    Execute Command          sysbus LoadBinary @${BUILD_DIR}/flash_image.bin 0x08000000
    Create Terminal Tester   sysbus.usart2
    Start Emulation
    Wait For Line On Uart    [STAGE] APP_START slot=A version=0.1.0    timeout=30
    Load Ota Image           ${BUILD_DIR}/ota_image.bin
    ${begin}=    Get Begin Line
    Send Line Chars          ${begin}
    Wait For Line On Uart    [STAGE] OTA_BEGIN slot=B    timeout=30
    ${count}=    Get Line Count
    FOR    ${i}    IN RANGE    ${count}
        ${line}=    Get Data Line    ${i}
        Send Line Chars          ${line}
        ${ack}=    Get Ack After Line    ${i}
        IF    '${ack}' != ''
            Wait For Line On Uart    ${ack}    timeout=30
        END
    END
    Send Line Chars          OTA_END
    Wait For Line On Uart    [STAGE] OTA_VERIFY_OK    timeout=30
    Wait For Line On Uart    [STAGE] OTA_PENDING_SET slot=B    timeout=30
    Wait For Line On Uart    OTA_DONE    timeout=30
    Execute Command          machine Reset
    Wait For Line On Uart    [STAGE] BOOT_JUMP slot=B    timeout=30
    Wait For Line On Uart    [STAGE] APP_START slot=B version=0.2.0    timeout=30
    Wait For Line On Uart    [STAGE] IMAGE_CONFIRMED slot=B    timeout=30
