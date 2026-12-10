/*
 * clock.c - see clock.h. The 72 MHz sequence is the one from project 1:
 * crystal (HSE) on -> 2 flash wait states -> PLL x9 -> switch to PLL.
 */
#include "clock.h"

#include "stm32f103.h"

#define HSI_HZ 8000000u
#define PLL_HZ 72000000u
#define STARTUP_TIMEOUT 200000u

static volatile uint32_t g_millis;
static uint32_t g_cpu_hz = HSI_HZ;
static int g_on_crystal;

void SysTick_Handler(void)
{
    g_millis++;
}

static int wait_for(volatile uint32_t *reg, uint32_t mask, uint32_t want)
{
    for (uint32_t i = 0; i < STARTUP_TIMEOUT; i++) {
        if ((*reg & mask) == want) {
            return 1;
        }
    }
    return 0;
}

static void start_systick(void)
{
    SYST_RVR = g_cpu_hz / 1000u - 1u;
    SYST_CVR = 0;
    SYST_CSR = SYST_CSR_CLKSOURCE | SYST_CSR_TICKINT | SYST_CSR_ENABLE;
}

void clock_init_hsi_8mhz(void)
{
    g_cpu_hz = HSI_HZ;
    start_systick();
}

void clock_init_72mhz(void)
{
    RCC_CR |= RCC_CR_HSEON;
    if (wait_for(&RCC_CR, RCC_CR_HSERDY, RCC_CR_HSERDY)) {
        FLASH_ACR = FLASH_ACR_LATENCY_2 | FLASH_ACR_PRFTBE;
        RCC_CFGR = RCC_CFGR_PLLSRC_HSE | RCC_CFGR_PLLMUL9 |
                   RCC_CFGR_PPRE1_DIV2 | RCC_CFGR_ADCPRE_DIV6;
        RCC_CR |= RCC_CR_PLLON;
        if (wait_for(&RCC_CR, RCC_CR_PLLRDY, RCC_CR_PLLRDY)) {
            RCC_CFGR |= RCC_CFGR_SW_PLL;
            g_on_crystal = wait_for(&RCC_CFGR, RCC_CFGR_SWS_MASK, RCC_CFGR_SWS_PLL);
        }
    }
    if (!g_on_crystal) { /* stay on HSI, cleanly */
        RCC_CFGR = 0;
        RCC_CR &= ~(RCC_CR_PLLON | RCC_CR_HSEON);
    }
    g_cpu_hz = g_on_crystal ? PLL_HZ : HSI_HZ;
    start_systick();

    /* TIM2 counts microseconds (for the DS18B20's 1-Wire timing). Its
     * clock is 72 MHz on the crystal (APB1 36 MHz, x2 for timers) or
     * 8 MHz on HSI. */
    RCC_APB1ENR |= RCC_APB1_TIM2;
    TIM2_PSC = g_cpu_hz / 1000000u - 1u;
    TIM2_ARR = 0xFFFFu;
    TIM2_EGR = TIM_EGR_UG;
    TIM2_CR1 = TIM_CR1_CEN;
}

void clock_delay_us(uint16_t us)
{
    uint16_t start = (uint16_t)TIM2_CNT;
    while ((uint16_t)((uint16_t)TIM2_CNT - start) < us) {
    }
}

void clock_stop_systick(void)
{
    SYST_CSR = 0;
}

uint32_t clock_millis(void)
{
    return g_millis;
}

void clock_delay_ms(uint32_t ms)
{
    uint32_t start = g_millis;
    while (g_millis - start < ms) {
    }
}

uint32_t clock_pclk2_hz(void)
{
    return g_cpu_hz; /* APB2 runs at the CPU clock in both setups */
}

int clock_on_crystal(void)
{
    return g_on_crystal;
}
