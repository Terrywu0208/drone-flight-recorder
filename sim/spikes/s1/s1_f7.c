#include <stdint.h>
#define REG32(a) (*(volatile uint32_t*)(a))
#define RCC_AHB1ENR REG32(0x40023830)
#define RCC_APB1ENR REG32(0x40023840)
#define GPIOA 0x40020000u
#define GPIOB 0x40020400u
#define MODER(b) REG32((b)+0x00)
#define OTYPER(b) REG32((b)+0x04)
#define AFRL(b) REG32((b)+0x20)
/* F7 USART2 */
#define U_CR1 REG32(0x40004400)
#define U_BRR REG32(0x4000440C)
#define U_ISR REG32(0x4000441C)
#define U_TDR REG32(0x40004428)
/* F7 I2C1 */
#define I_CR1 REG32(0x40005400)
#define I_CR2 REG32(0x40005404)
#define I_TIMINGR REG32(0x40005410)
#define I_ISR REG32(0x40005418)
#define I_ICR REG32(0x4000541C)
#define I_RXDR REG32(0x40005424)
#define I_TXDR REG32(0x40005428)
static void uart_putc(char c){ while(!(U_ISR&(1u<<7))){} U_TDR=(uint32_t)c; }
static void uart_puts(const char*s){ while(*s) uart_putc(*s++); }
static void uart_hex32(uint32_t v){ const char*h="0123456789ABCDEF"; for(int i=28;i>=0;i-=4) uart_putc(h[(v>>i)&0xF]); }
static void uart_u32(uint32_t v){ char b[11]; int i=0; if(!v){uart_putc('0');return;} while(v){b[i++]='0'+(v%10); v/=10;} while(i) uart_putc(b[--i]); }
#define WAITD(cond, name) do{ uint32_t t=80000; while(!(cond)){ if(--t==0){ uart_puts(" TO:"); uart_puts(name); return -1; } } }while(0)
#define SADD (0x76u<<1)
static int read_regs(uint8_t reg, uint8_t* buf, int n){
    I_CR2 = SADD | ((uint32_t)1<<16) | (1u<<13);           /* write 1 byte, START */
    WAITD(I_ISR&(1u<<1), "TXIS"); I_TXDR = reg;
    WAITD(I_ISR&(1u<<6), "TCw");
    I_CR2 = SADD | (1u<<10) | ((uint32_t)n<<16) | (1u<<13); /* read n bytes, START */
    for(int i=0;i<n;i++){ WAITD(I_ISR&(1u<<2), "RXNE"); buf[i]=(uint8_t)I_RXDR; }
    WAITD(I_ISR&(1u<<6), "TCr");
    I_CR2 |= (1u<<14);                                       /* STOP */
    WAITD(I_ISR&(1u<<5), "STOPF");
    I_ICR = (1u<<5);
    return 0;
}
int main(void){
    RCC_AHB1ENR |= (1u<<0)|(1u<<1);
    RCC_APB1ENR |= (1u<<17)|(1u<<21)|(1u<<0);
    MODER(GPIOA) = (MODER(GPIOA)&~((3u<<4)|(3u<<6)))|((2u<<4)|(2u<<6));
    AFRL(GPIOA) = (AFRL(GPIOA)&~((0xFu<<8)|(0xFu<<12)))|((7u<<8)|(7u<<12));
    U_BRR = 139; U_CR1 = (1u<<0)|(1u<<3);
    MODER(GPIOB) = (MODER(GPIOB)&~((3u<<12)|(3u<<14)))|((2u<<12)|(2u<<14));
    OTYPER(GPIOB) |= (1u<<6)|(1u<<7);
    AFRL(GPIOB) = (AFRL(GPIOB)&~((0xFu<<24)|(0xFu<<28)))|((4u<<24)|(4u<<28));
    I_TIMINGR = 0x00303D5Bu;
    I_CR1 = (1u<<0);
    /* TIM2 1kHz virtual timer */
    REG32(0x40000028) = 15999; REG32(0x4000002C) = 0xFFFFFFFFu; REG32(0x40000000) = 1;
    uart_puts("[SPIKE] S1-F7 start\r\n");
    uint32_t fails = 0; uint32_t t0 = REG32(0x40000024);
    for (uint32_t i=0;i<1000;i++){
        uint8_t id=0; uint8_t d[8];
        if (read_regs(0xD0,&id,1)!=0 || id!=0x60) fails++;
        else if (read_regs(0xF7,d,8)!=0) fails++;
        if ((i%100)==99){ uart_puts("[SPIKE] iter="); uart_u32(i+1); uart_puts(" fails="); uart_u32(fails); uart_puts("\r\n"); }
        if (fails>20){ uart_puts("[SPIKE] abort\r\n"); break; }
    }
    uint32_t dt = REG32(0x40000024) - t0;
    uart_puts("[SPIKE] S1-F7 fails="); uart_u32(fails); uart_puts(" virtual_ms="); uart_u32(dt);
    uart_puts(fails==0 ? " result=PASS\r\n" : " result=FAIL\r\n");
    for(;;){}
}
