@ Application startup: full exception vector table.
@ The bootloader keeps the minimal table in startup.s (it enables no
@ interrupts). The application needs the FreeRTOS port handlers
@ (SVCall, PendSV, SysTick) and the TIM2 timebase IRQ, so it links this
@ table instead. The image header occupies the first 32 bytes of the
@ slot; the linker script places .isr_vector right after it.
    .syntax unified
    .cpu cortex-m7
    .thumb
    .extern vPortSVCHandler
    .extern xPortPendSVHandler
    .extern xPortSysTickHandler
    .extern TIM2_IRQHandler
    .section .isr_vector, "a", %progbits
    .word _estack
    .word Reset_Handler
    .word Fault_Trampoline   @ NMI
    .word Fault_Trampoline   @ HardFault
    .word Fault_Trampoline   @ MemManage
    .word Fault_Trampoline   @ BusFault
    .word Fault_Trampoline   @ UsageFault
    .word 0, 0, 0, 0        @ reserved
    .word vPortSVCHandler   @ SVCall
    .word Default_Handler   @ DebugMon
    .word 0                 @ reserved
    .word xPortPendSVHandler @ PendSV
    .word xPortSysTickHandler @ SysTick
    @ external interrupts 0..27 -> default
    .rept 28
    .word Default_Handler
    .endr
    .word TIM2_IRQHandler   @ IRQ 28: TIM2 update (timebase wrap)
    .rept 16
    .word Default_Handler
    .endr
    .section .text.Reset_Handler, "ax", %progbits
    .globl Reset_Handler
    .thumb_func
Reset_Handler:
    @ copy .data from flash (FreeRTOS and the app keep initialised state)
    ldr r0, =_sidata
    ldr r1, =_sdata
    ldr r2, =_edata
1:  cmp r1, r2
    bge 2f
    ldr r3, [r0], #4
    str r3, [r1], #4
    b 1b
2:  ldr r0, =_sbss
    ldr r1, =_ebss
    movs r2, #0
3:  cmp r0, r1
    bge 4f
    str r2, [r0], #4
    b 3b
4:  bl main
    b .
    .section .text.Default_Handler, "ax", %progbits
    .globl Default_Handler
    .thumb_func
Default_Handler:
    b .

    .section .text.Fault_Trampoline, "ax", %progbits
    .globl Fault_Trampoline
    .thumb_func
Fault_Trampoline:
    ldr r0, =g_fault_msp
    mrs r1, msp
    str r1, [r0]
    ldr r0, =g_fault_psp
    mrs r1, psp
    str r1, [r0]
    b fault_report
