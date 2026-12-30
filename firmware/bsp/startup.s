@ Minimal vector table + reset handler for bootloader and application.
@ The application image header occupies the first 32 bytes of its slot;
@ the linker script places .isr_vector right after it.
    .syntax unified
    .cpu cortex-m7
    .thumb
    .section .isr_vector, "a", %progbits
    .word _estack
    .word Reset_Handler
    .section .text.Reset_Handler, "ax", %progbits
    .globl Reset_Handler
    .thumb_func
Reset_Handler:
    @ copy .data from flash (flash_if keeps initialised state: the
    @ torn-write budget must read -1, not the 0 that uninitialised RAM
    @ would give — without this copy the first flash program in the
    @ bootloader silently aborted as an injected torn write)
    ldr r0, =_sidata
    ldr r1, =_sdata
    ldr r2, =_edata
1:  cmp r1, r2
    bge 2f
    ldr r3, [r0], #4
    str r3, [r1], #4
    b 1b
2:  @ zero .bss
    ldr r0, =_sbss
    ldr r1, =_ebss
    movs r2, #0
3:  cmp r0, r1
    bge 4f
    str r2, [r0], #4
    b 3b
4:  bl main
    b .
