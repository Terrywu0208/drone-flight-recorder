/* console — USART2 text output + contract marker helpers.
 * Marker formats are the P3 contract (docs/uart-protocol.md); do not change
 * a format here without changing the document and announcing it. */
#pragma once
#include <stdint.h>

void console_init(void);            /* USART2 @ 115200, PA2/PA3 AF7 */
void console_putc(char c);
int console_getc_nonblock(void);   /* received byte or -1 (USART2 RX) */
void console_puts(const char *s);
void console_u32(uint32_t v);
void console_hex(uint32_t v, int digits);

/* Emit "[STAGE] <name> <kv...>\n" — kv may be NULL. */
void console_stage(const char *name, const char *kv);
