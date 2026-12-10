/*
 * stm32f103.h - the registers this project uses, written by hand from
 * ST's reference manual RM0008 and the Cortex-M3 programming manual
 * PM0056. Project 1 explains the idea; this file adds FLASH programming,
 * the independent watchdog (IWDG) and the System Control Block (SCB).
 */
#ifndef STM32F103_H
#define STM32F103_H

#include <stdint.h>

#define REG32(addr) (*(volatile uint32_t *)(addr))

/* ---- RCC: clocks and resets (RM0008 section 7.3) ------------------- */
#define RCC_BASE 0x40021000u
#define RCC_CR REG32(RCC_BASE + 0x00u)
#define RCC_CFGR REG32(RCC_BASE + 0x04u)
#define RCC_APB2RSTR REG32(RCC_BASE + 0x0Cu)
#define RCC_APB2ENR REG32(RCC_BASE + 0x18u)
#define RCC_APB1ENR REG32(RCC_BASE + 0x1Cu)
#define RCC_CSR REG32(RCC_BASE + 0x24u)
#define RCC_APB1_TIM2 (1u << 0)

#define RCC_CR_HSEON (1u << 16)
#define RCC_CR_HSERDY (1u << 17)
#define RCC_CR_PLLON (1u << 24)
#define RCC_CR_PLLRDY (1u << 25)
#define RCC_CFGR_SW_PLL (2u << 0)
#define RCC_CFGR_SWS_MASK (3u << 2)
#define RCC_CFGR_SWS_PLL (2u << 2)
#define RCC_CFGR_PPRE1_DIV2 (4u << 8)
#define RCC_CFGR_ADCPRE_DIV6 (2u << 14)
#define RCC_CFGR_PLLSRC_HSE (1u << 16)
#define RCC_CFGR_PLLMUL9 (7u << 18)

#define RCC_APB2_AFIO (1u << 0)
#define RCC_APB2_IOPA (1u << 2)
#define RCC_APB2_IOPB (1u << 3)
#define RCC_APB2_IOPC (1u << 4)
#define RCC_APB2_ADC1 (1u << 9)
#define RCC_APB2_USART1 (1u << 14)

/* RCC_CSR tells WHY the chip reset. Cleared by writing RMVF. */
#define RCC_CSR_RMVF (1u << 24)
#define RCC_CSR_PINRSTF (1u << 26)  /* RESET button */
#define RCC_CSR_PORRSTF (1u << 27)  /* power on */
#define RCC_CSR_SFTRSTF (1u << 28)  /* software reset */
#define RCC_CSR_IWDGRSTF (1u << 29) /* watchdog fired */

/* ---- FLASH interface (RM0008 section 3.3.3, PM0075) ----------------- */
#define FLASH_IF_BASE 0x40022000u
#define FLASH_ACR REG32(FLASH_IF_BASE + 0x00u)
#define FLASH_KEYR REG32(FLASH_IF_BASE + 0x04u)
#define FLASH_SR REG32(FLASH_IF_BASE + 0x0Cu)
#define FLASH_CR REG32(FLASH_IF_BASE + 0x10u)
#define FLASH_AR REG32(FLASH_IF_BASE + 0x14u)

#define FLASH_ACR_LATENCY_2 (2u << 0)
#define FLASH_ACR_PRFTBE (1u << 4)
#define FLASH_KEY1 0x45670123u /* the two "unlock" keys, in this order */
#define FLASH_KEY2 0xCDEF89ABu
#define FLASH_SR_BSY (1u << 0)
#define FLASH_SR_PGERR (1u << 2)    /* programmed a non-erased half-word */
#define FLASH_SR_WRPRTERR (1u << 4) /* page is write-protected */
#define FLASH_SR_EOP (1u << 5)
#define FLASH_CR_PG (1u << 0)
#define FLASH_CR_PER (1u << 1)
#define FLASH_CR_STRT (1u << 6)
#define FLASH_CR_LOCK (1u << 7)

/* ---- IWDG: independent watchdog (RM0008 section 19) ----------------- */
#define IWDG_BASE 0x40003000u
#define IWDG_KR REG32(IWDG_BASE + 0x00u)
#define IWDG_PR REG32(IWDG_BASE + 0x04u)
#define IWDG_RLR REG32(IWDG_BASE + 0x08u)
#define IWDG_SR REG32(IWDG_BASE + 0x0Cu)

#define IWDG_KEY_START 0xCCCCu
#define IWDG_KEY_ACCESS 0x5555u
#define IWDG_KEY_RELOAD 0xAAAAu

/* ---- GPIO (RM0008 section 9) ---------------------------------------- */
#define GPIOA_BASE 0x40010800u
#define GPIOB_BASE 0x40010C00u
#define GPIOC_BASE 0x40011000u
#define GPIO_CRL(base) REG32((base) + 0x00u)
#define GPIO_CRH(base) REG32((base) + 0x04u)
#define GPIO_IDR(base) REG32((base) + 0x08u)
#define GPIO_ODR(base) REG32((base) + 0x0Cu)
#define GPIO_BSRR(base) REG32((base) + 0x10u)

/* ---- USART1 (RM0008 section 27) ------------------------------------- */
#define USART1_BASE 0x40013800u
#define USART1_SR REG32(USART1_BASE + 0x00u)
#define USART1_DR REG32(USART1_BASE + 0x04u)
#define USART1_BRR REG32(USART1_BASE + 0x08u)
#define USART1_CR1 REG32(USART1_BASE + 0x0Cu)

#define USART_SR_ORE (1u << 3) /* overrun: a byte arrived before we read the last */
#define USART_SR_RXNE (1u << 5)
#define USART_SR_TC (1u << 6)  /* last byte fully sent */
#define USART_SR_TXE (1u << 7)
#define USART_CR1_RE (1u << 2)
#define USART_CR1_TE (1u << 3)
#define USART_CR1_UE (1u << 13)

/* ---- TIM2: a free-running 1 MHz counter for microsecond delays ------ */
#define TIM2_BASE 0x40000000u
#define TIM2_CR1 REG32(TIM2_BASE + 0x00u)
#define TIM2_EGR REG32(TIM2_BASE + 0x14u)
#define TIM2_CNT REG32(TIM2_BASE + 0x24u)
#define TIM2_PSC REG32(TIM2_BASE + 0x28u)
#define TIM2_ARR REG32(TIM2_BASE + 0x2Cu)
#define TIM_CR1_CEN (1u << 0)
#define TIM_EGR_UG (1u << 0)

/* ---- Cortex-M3 core: SysTick and SCB (PM0056 sections 4.4, 4.5) ----- */
#define SYST_CSR REG32(0xE000E010u)
#define SYST_RVR REG32(0xE000E014u)
#define SYST_CVR REG32(0xE000E018u)
#define SYST_CSR_ENABLE (1u << 0)
#define SYST_CSR_TICKINT (1u << 1)
#define SYST_CSR_CLKSOURCE (1u << 2)

#define SCB_VTOR REG32(0xE000ED08u)  /* where the vector table is */
#define SCB_AIRCR REG32(0xE000ED0Cu) /* write 0x05FA0004 = reset the chip */
#define SCB_AIRCR_SYSRESET 0x05FA0004u

#endif /* STM32F103_H */
