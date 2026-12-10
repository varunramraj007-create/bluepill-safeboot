/*
 * uart.c - see uart.h.
 */
#include "uart.h"

#include "clock.h"
#include "gpio.h"
#include "stm32f103.h"

#define UART_FLUSH_TIMEOUT 100000u

void uart_init(uint32_t baud)
{
    RCC_APB2ENR |= RCC_APB2_USART1 | RCC_APB2_IOPA;
    gpio_config(GPIOA_BASE, 9, GPIO_CFG_AF_OUTPUT);
    gpio_config(GPIOA_BASE, 10, GPIO_CFG_INPUT_PULL);
    gpio_write(GPIOA_BASE, 10, 1); /* pull-up on RX */

    uint32_t pclk = clock_pclk2_hz();
    USART1_BRR = (pclk + baud / 2u) / baud;
    USART1_CR1 = USART_CR1_UE | USART_CR1_TE | USART_CR1_RE;
}

void uart_deinit(void)
{
    uart_flush();
    USART1_CR1 = 0;
    RCC_APB2RSTR |= RCC_APB2_USART1; /* pulse the peripheral's reset line */
    RCC_APB2RSTR &= ~RCC_APB2_USART1;
}

void uart_write(const uint8_t *data, size_t len)
{
    for (size_t i = 0; i < len; i++) {
        while (!(USART1_SR & USART_SR_TXE)) {
        }
        USART1_DR = data[i];
    }
}

int uart_try_read(uint8_t *byte)
{
    uint32_t sr = USART1_SR;
    if (!(sr & (USART_SR_RXNE | USART_SR_ORE))) {
        return 0;
    }
    /* Reading DR clears RXNE and, after reading SR, also ORE. A lost
     * byte (overrun) just damages a packet; its CRC catches that and
     * sbflash sends the packet again. */
    *byte = (uint8_t)USART1_DR;
    return (sr & USART_SR_RXNE) ? 1 : 0;
}

void uart_flush(void)
{
    for (uint32_t i = 0; i < UART_FLUSH_TIMEOUT && !(USART1_SR & USART_SR_TC); i++) {
    }
}

void uart_puts(const char *s)
{
    while (*s) {
        uart_write((const uint8_t *)s++, 1);
    }
}

void uart_put_u32(uint32_t value)
{
    char digits[10];
    int n = 0;
    do {
        digits[n++] = (char)('0' + value % 10u);
        value /= 10u;
    } while (value > 0u);
    while (n > 0) {
        uart_write((const uint8_t *)&digits[--n], 1);
    }
}

void uart_put_version(uint32_t version)
{
    uart_put_u32((version >> 16) & 0xFFFFu);
    uart_puts(".");
    uart_put_u32((version >> 8) & 0xFFu);
    uart_puts(".");
    uart_put_u32(version & 0xFFu);
}
