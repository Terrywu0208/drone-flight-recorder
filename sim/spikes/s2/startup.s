.syntax unified
.cpu cortex-m4
.thumb
.section .isr_vector, "a", %progbits
.word _estack
.word Reset_Handler
.section .text.Reset_Handler, "ax", %progbits
.globl Reset_Handler
Reset_Handler:
    bl main
    b .
.section .bss
