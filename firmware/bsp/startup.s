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
    @ zero .bss
    ldr r0, =_sbss
    ldr r1, =_ebss
    movs r2, #0
1:  cmp r0, r1
    bge 2f
    str r2, [r0], #4
    b 1b
2:  bl main
    b .
