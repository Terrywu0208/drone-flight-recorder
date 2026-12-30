/* Application, slot B: linked to run at SLOT_A_ADDR + 128-byte header region (32-byte header + padding, VTOR alignment). */
ENTRY(Reset_Handler)
_estack = 0x20040000;
MEMORY {
    FLASH (rx)  : ORIGIN = 0x08080080, LENGTH = 256K - 128
    RAM   (rwx) : ORIGIN = 0x20000000, LENGTH = 256K
}
SECTIONS {
    .isr_vector : { KEEP(*(.isr_vector)) } > FLASH
    .text : { *(.text*) *(.rodata*) } > FLASH
    .data : { _sdata = .; *(.data*) _edata = .; } > RAM AT > FLASH
    .bss : { _sbss = .; *(.bss*) *(COMMON) _ebss = .; } > RAM
}

_sidata = LOADADDR(.data);
