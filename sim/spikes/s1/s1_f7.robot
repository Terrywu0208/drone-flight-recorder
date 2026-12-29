*** Variables ***
${ELF_PATH}       /home/hatch/workspace/drone-flight-recorder-work/spike-s1/s1_f7.elf

*** Test Cases ***
S1 F7 BME280 I2C stress 1000 iterations
    Execute Command          mach create
    Execute Command          machine LoadPlatformDescription @platforms/boards/f7_bme280.repl
    Execute Command          sysbus LoadELF @${ELF_PATH}
    Execute Command          emulation SetGlobalAdvanceImmediately true
    Create Terminal Tester   sysbus.usart2
    Start Emulation
    Wait For Line On Uart    [SPIKE] S1-F7 start    timeout=60
    Wait For Line On Uart    \[SPIKE\] S1-F7 fails=0 virtual_ms=[0-9]+ result=PASS    treatAsRegex=true    timeout=600
