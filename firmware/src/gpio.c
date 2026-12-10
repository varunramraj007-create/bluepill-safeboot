/*
 * gpio.c - see gpio.h.
 */
#include "gpio.h"

#include "stm32f103.h"

void gpio_enable_ports(void)
{
    RCC_APB2ENR |= RCC_APB2_IOPA | RCC_APB2_IOPB | RCC_APB2_IOPC | RCC_APB2_AFIO;
}

void gpio_config(uint32_t port, unsigned pin, uint32_t cfg)
{
    volatile uint32_t *cr = (pin < 8u) ? &GPIO_CRL(port) : &GPIO_CRH(port);
    uint32_t shift = (pin % 8u) * 4u;
    *cr = (*cr & ~(0xFu << shift)) | (cfg << shift);
}

void gpio_write(uint32_t port, unsigned pin, int high)
{
    GPIO_BSRR(port) = high ? (1u << pin) : (1u << (pin + 16u));
}

void gpio_toggle(uint32_t port, unsigned pin)
{
    gpio_write(port, pin, !((GPIO_ODR(port) >> pin) & 1u));
}

void led_init(void)
{
    gpio_config(LED_PORT, LED_PIN, GPIO_CFG_OUTPUT);
    led_set(0);
}

void led_set(int on)
{
    gpio_write(LED_PORT, LED_PIN, !on); /* active low */
}

void led_toggle(void)
{
    gpio_toggle(LED_PORT, LED_PIN);
}
