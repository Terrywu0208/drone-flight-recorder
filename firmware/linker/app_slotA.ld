/* Application, slot A: linked to run at SLOT_A_ADDR + 32-byte image header. */
ENTRY(Reset_Handler)
_estack = 0x20010000;
MEMORY {
    FLASH (rx)  : ORIGIN = 0x08020020, LENGTH = 256K - 32
    RAM   (rwx) : ORIGIN = 0x20000000, LENGTH = 64K
}
SECTIONS {
    .isr_vector : { KEEP(*(.isr_vector)) } > FLASH
    .text : { *(.text*) *(.rodata*) } > FLASH
    .data : { *(.data*) } > RAM AT > FLASH
    .bss : { _sbss = .; *(.bss*) *(COMMON) _ebss = .; } > RAM
}
