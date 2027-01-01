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
    @ Enable the FPU (CPACR full access for CP10/CP11) BEFORE any C
    @ runs: the tree is compiled hard-float, and the compiler freely
    @ uses VFP registers for 64-bit moves in ordinary C (the Ed25519
    @ verifier's SHA-512 state initialisation was the first place
    @ this bit — a VFP instruction with the FPU off raises a NOCP
    @ UsageFault and the boot died silently in the default handler).
    @ The application gets this from the FreeRTOS port at scheduler
    @ start; the bootloader has no scheduler, so it happens here.
    ldr r0, =0xE000ED88
    ldr r1, [r0]
    orr r1, r1, #(0xF << 20)
    str r1, [r0]
    dsb
    isb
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
