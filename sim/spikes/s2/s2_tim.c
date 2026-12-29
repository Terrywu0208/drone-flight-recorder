/* S2 probe: does TIM2 count on the stm32f746 platform? Sequence per
 * STM32_Timer model source: PSC, ARR (>0 required), EGR.UG, CR1.CEN. */
#include <stdint.h>
#define REG32(a) (*(volatile uint32_t *)(a))
#define RCC_APB1ENR REG32(0x40023840)
#define TIM2 0x40000000u
#define T_CR1 REG32(TIM2+0x00)
#define T_EGR REG32(TIM2+0x14)
#define T_CNT REG32(TIM2+0x24)
#define T_PSC REG32(TIM2+0x28)
#define T_ARR REG32(TIM2+0x2C)
#define U_CR1 REG32(0x40004400)
#define U_BRR REG32(0x4000440C)
#define U_ISR REG32(0x4000441C)
#define U_TDR REG32(0x40004428)
#define SYST_CSR REG32(0xE000E010)
#define SYST_RVR REG32(0xE000E014)
#define SYST_CVR REG32(0xE000E018)
static void uinit(void){ REG32(0x40023830)|=1u; RCC_APB1ENR|=(1u<<17);
  REG32(0x40020000)=(REG32(0x40020000)&~((3u<<4)|(3u<<6)))|((2u<<4)|(2u<<6));
  REG32(0x40020020)=(REG32(0x40020020)&~((0xFu<<8)|(0xFu<<12)))|((7u<<8)|(7u<<12));
  U_BRR=139; U_CR1=0xD; }
static void pc(char c){ while(!(U_ISR&(1u<<7))){} U_TDR=c; }
static void ps(const char*s){ while(*s) pc(*s++); }
static void pu(uint32_t v){ char b[11]; int i=0; if(!v){pc('0');return;} while(v){b[i++]='0'+v%10; v/=10;} while(i) pc(b[--i]); }
int main(void){
  uinit();
  SYST_RVR = 0x00FFFFFF; SYST_CVR = 0; SYST_CSR = 0x5;   /* SysTick on, CPU clock */
  RCC_APB1ENR |= (1u<<0);                                 /* TIM2 clock */
  T_PSC = 0; T_ARR = 0xFFFFFFFFu; T_EGR = 1; T_CR1 = 1;   /* UG then CEN */
  uint32_t c0 = T_CNT, s0 = SYST_CVR;
  volatile uint32_t i; for(i=0;i<3000000;i++){}
  uint32_t c1 = T_CNT, s1 = SYST_CVR;
  ps("TIM2 cnt0="); pu(c0); ps(" cnt1="); pu(c1); ps("\n");
  ps("SYST cvr0="); pu(s0); ps(" cvr1="); pu(s1); ps("\n");
  for(;;){}
}
