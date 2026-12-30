/* OTA test fixture: slot B image (vector table at slot base + 128). */
ENTRY(Reset_Handler)
_estack = 0x20040000;
MEMORY {
    FLASH (rx)  : ORIGIN = 0x08080080, LENGTH = 256K
    RAM   (rwx) : ORIGIN = 0x20000000, LENGTH = 256K
}
SECTIONS {
    .isr_vector : { KEEP(*(.isr_vector)) } > FLASH
    .text : { *(.text*) *(.rodata*) } > FLASH
    .data : { _sdata = .; *(.data*) _edata = .; } > RAM AT > FLASH
    _sidata = LOADADDR(.data);
    .bss : { _sbss = .; *(.bss*) *(COMMON) _ebss = .; } > RAM
}
