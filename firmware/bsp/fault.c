/* Fault reporter: prints the exception number and the stacked PCs from
 * BOTH stack candidates (the trampoline cannot always tell which stack
 * the hardware used), plus CFSR. Turns a silent spin into evidence. */
#include <stdint.h>
#include "console.h"
#include "stm32f746.h"

#define SCB_CFSR REG32(0xE000ED28)
#define SCB_HFSR REG32(0xE000ED2C)
#define SCB_ICSR REG32(0xE000ED04)

extern uint32_t *g_fault_msp;
extern uint32_t *g_fault_psp;

uint32_t *g_fault_msp;
uint32_t *g_fault_psp;

void fault_report(void)
{
    console_puts("FAULT exc=");
    console_u32(SCB_ICSR & 0x1FFu);
    console_puts(" pc_msp=");
    console_u32(g_fault_msp[6]);
    console_puts(" pc_psp=");
    console_u32(g_fault_psp[6]);
    console_puts(" lr_psp=");
    console_u32(g_fault_psp[5]);
    console_puts(" cfsr=");
    console_u32(SCB_CFSR);
    console_puts(" hfsr=");
    console_u32(SCB_HFSR);
    console_puts("\n");
    for (;;) { }
}
