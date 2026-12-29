/* Bootloader: sector 0 of the F746 flash (32 KB @ 0x08000000). */
ENTRY(Reset_Handler)
_estack = 0x20010000;            /* top of DTCM (64 KB @ 0x20000000) */
MEMORY {
    FLASH (rx)  : ORIGIN = 0x08000000, LENGTH = 32K
    RAM   (rwx) : ORIGIN = 0x20000000, LENGTH = 64K
}
SECTIONS {
    .isr_vector : { KEEP(*(.isr_vector)) } > FLASH
    .text : { *(.text*) *(.rodata*) } > FLASH
    .data : { *(.data*) } > RAM AT > FLASH
    .bss : { _sbss = .; *(.bss*) *(COMMON) _ebss = .; } > RAM
}
