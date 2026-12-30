#include "console.h"
#include "stm32f746.h"

void console_init(void)
{
    RCC_AHB1ENR |= RCC_AHB1ENR_GPIOA;
    RCC_APB1ENR |= RCC_APB1ENR_USART2;
    GPIO_MODER(GPIOA_BASE) = (GPIO_MODER(GPIOA_BASE) & ~((3u << 4) | (3u << 6)))
                             | ((2u << 4) | (2u << 6));       /* PA2/PA3 AF */
    GPIO_AFRL(GPIOA_BASE) = (GPIO_AFRL(GPIOA_BASE) & ~((0xFu << 8) | (0xFu << 12)))
                            | ((7u << 8) | (7u << 12));       /* AF7 */
    U_BRR = 139;                       /* 16 MHz / 115200 */
    U_CR1 = U_CR1_UE | U_CR1_TE | U_CR1_RE;
}

void console_putc(char c)
{
    while (!(U_ISR & U_ISR_TXE)) { }
    U_TDR = (uint32_t)c;
}

int console_getc_nonblock(void)
{
    if (!(U_ISR & U_ISR_RXNE)) return -1;
    return (int)(U_RDR & 0xFFu);
}

void console_puts(const char *s)
{
    while (*s) console_putc(*s++);
}

void console_u32(uint32_t v)
{
    char buf[11];
    int i = 0;
    if (!v) { console_putc('0'); return; }
    while (v) { buf[i++] = (char)('0' + (v % 10)); v /= 10; }
    while (i) console_putc(buf[--i]);
}

void console_hex(uint32_t v, int digits)
{
    const char *h = "0123456789abcdef";
    for (int i = (digits - 1) * 4; i >= 0; i -= 4)
        console_putc(h[(v >> i) & 0xF]);
}

void console_stage(const char *name, const char *kv)
{
    console_puts("[STAGE] ");
    console_puts(name);
    if (kv) { console_putc(' '); console_puts(kv); }
    console_puts("\n");
}
