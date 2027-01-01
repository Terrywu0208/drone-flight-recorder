/* stm32f746.h — minimal register map for the simulated STM32F746 (RM0410).
 * Only what the firmware uses. No HAL, by project rule. */
#pragma once
#include <stdint.h>
#define REG32(a) (*(volatile uint32_t *)(a))

/* RCC */
#define RCC_AHB1ENR REG32(0x40023830)
#define RCC_APB1ENR REG32(0x40023840)
#define RCC_AHB1ENR_GPIOA (1u << 0)
#define RCC_AHB1ENR_GPIOB (1u << 1)
#define RCC_APB1ENR_USART2 (1u << 17)
#define RCC_APB1ENR_I2C1 (1u << 21)
#define RCC_APB1ENR_TIM2 (1u << 0)
#define RCC_APB2ENR REG32(0x40023844)
#define RCC_APB2ENR_SPI1 (1u << 12)

/* GPIO */
#define GPIOA_BASE 0x40020000u
#define GPIOB_BASE 0x40020400u
#define GPIO_MODER(b)  REG32((b) + 0x00)
#define GPIO_OTYPER(b) REG32((b) + 0x04)
#define GPIO_ODR(b)    REG32((b) + 0x14)
#define GPIO_BSRR(b)   REG32((b) + 0x18)
#define GPIO_AFRL(b)   REG32((b) + 0x20)
#define GPIO_AFRH(b)   REG32((b) + 0x24)

/* USART2 (STM32F7 USART register model) */
#define USART2_BASE 0x40004400u
#define U_CR1 REG32(USART2_BASE + 0x00)
#define U_BRR REG32(USART2_BASE + 0x0C)
#define U_ISR REG32(USART2_BASE + 0x1C)
#define U_TDR REG32(USART2_BASE + 0x28)
#define U_RDR REG32(USART2_BASE + 0x24)
#define U_ISR_TXE (1u << 7)
#define U_ISR_RXNE (1u << 5)
#define U_CR1_UE (1u << 0)
#define U_CR1_RE (1u << 2)
#define U_CR1_TE (1u << 3)

/* I2C1 (STM32F7 I2C register model) */
#define I2C1_BASE 0x40005400u
#define I_CR1     REG32(I2C1_BASE + 0x00)
#define I_CR2     REG32(I2C1_BASE + 0x04)
#define I_TIMINGR REG32(I2C1_BASE + 0x10)
#define I_ISR     REG32(I2C1_BASE + 0x18)
#define I_ICR     REG32(I2C1_BASE + 0x1C)
#define I_RXDR    REG32(I2C1_BASE + 0x24)
#define I_TXDR    REG32(I2C1_BASE + 0x28)
#define I_CR1_PE     (1u << 0)
#define I_CR2_START  (1u << 13)
#define I_CR2_STOP   (1u << 14)
#define I_CR2_RD_WRN (1u << 10)
#define I_ISR_TXIS (1u << 1)
#define I_ISR_RXNE (1u << 2)
#define I_ISR_NACKF (1u << 4)
#define I_ISR_STOPF (1u << 5)
#define I_ISR_TC (1u << 6)
#define I_ICR_STOPCF (1u << 5)
#define I_ICR_NACKCF (1u << 4)

/* SPI1 (STM32F7 SPI register model, APB2) */
#define SPI1_BASE 0x40013000u
#define S_CR1 REG32(SPI1_BASE + 0x00)
#define S_CR2 REG32(SPI1_BASE + 0x04)
#define S_SR  REG32(SPI1_BASE + 0x08)
#define S_DR8 (*(volatile uint8_t *)(SPI1_BASE + 0x0C))
#define S_CR1_MSTR (1u << 2)
#define S_CR1_SPE  (1u << 6)
#define S_CR1_SSI  (1u << 8)
#define S_CR1_SSM  (1u << 9)
#define S_CR2_DS_8BIT (7u << 8)
#define S_CR2_FRXTH (1u << 12)
#define S_SR_RXNE (1u << 0)
#define S_SR_TXE  (1u << 1)
#define S_SR_BSY  (1u << 7)

/* Cortex-M system registers */
#define SCB_VTOR REG32(0xE000ED08)
#define SYST_CSR REG32(0xE000E010)
#define SYST_RVR REG32(0xE000E014)
#define SYST_CVR REG32(0xE000E018)

/* TIM2 (general-purpose timer, APB1) */
#define TIM2_BASE 0x40000000u
#define TIM2_CR1  REG32(TIM2_BASE + 0x00)
#define TIM2_DIER REG32(TIM2_BASE + 0x0C)
#define TIM2_SR   REG32(TIM2_BASE + 0x10)
#define TIM2_EGR  REG32(TIM2_BASE + 0x14)
#define TIM2_CNT  REG32(TIM2_BASE + 0x24)
#define TIM2_PSC  REG32(TIM2_BASE + 0x28)
#define TIM2_ARR  REG32(TIM2_BASE + 0x2C)
#define TIM_CR1_CEN (1u << 0)
#define TIM_DIER_UIE (1u << 0)
#define TIM_SR_UIF (1u << 0)
#define TIM_EGR_UG (1u << 0)

/* NVIC (external interrupt controller) */
#define NVIC_ISER(n) REG32(0xE000E100 + 4u * (n))
#define NVIC_IPR8(n) (*(volatile uint8_t *)(0xE000E400 + (n)))
