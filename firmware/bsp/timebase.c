#include "timebase.h"
#include "stm32f746.h"

static volatile uint32_t s_high;   /* upper 32 bits, bumped by the update IRQ */

void TIM2_IRQHandler(void)
{
    if (TIM2_SR & TIM_SR_UIF) {
        TIM2_SR = ~TIM_SR_UIF;
        s_high++;
    }
}

void timebase_init(void)
{
    RCC_APB1ENR |= RCC_APB1ENR_TIM2;
    TIM2_PSC = 9;                    /* 10 MHz -> 1 MHz (simulated model clock) */
    TIM2_ARR = 0xFFFFFFFFu;
    TIM2_EGR = TIM_EGR_UG;           /* latch PSC, generate update */
    TIM2_SR = 0;                     /* the UG above sets UIF; clear it */
    TIM2_DIER |= TIM_DIER_UIE;
    TIM2_CR1 |= TIM_CR1_CEN;
    /* TIM2 is IRQ 28; lowest priority — it calls no RTOS API. */
    NVIC_IPR8(28) = 0xF0;
    NVIC_ISER(28 >> 5) = 1u << (28 & 31);
}

uint64_t timebase_now_us(void)
{
    uint32_t hi_before, hi_after, cnt;
    do {                             /* read consistently across a wrap */
        hi_before = s_high;
        cnt = TIM2_CNT;
        hi_after = s_high;
    } while (hi_before != hi_after);
    return ((uint64_t)hi_after << 32) | cnt;
}
