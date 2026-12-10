/*
 * gpio.h - pin setup. Each STM32F1 pin has a 4-bit config (CNF:MODE),
 * pins 0-7 in CRL and 8-15 in CRH (RM0008 section 9.2, table 20).
 */
#ifndef GPIO_H
#define GPIO_H

#include <stdint.h>

#define GPIO_CFG_ANALOG 0x0u
#define GPIO_CFG_INPUT_PULL 0x8u /* pull-up if ODR bit = 1 */
#define GPIO_CFG_OUTPUT 0x2u     /* push-pull, 2 MHz */
#define GPIO_CFG_AF_OUTPUT 0xBu  /* peripheral-driven, 50 MHz (UART TX) */

void gpio_enable_ports(void);
void gpio_config(uint32_t port, unsigned pin, uint32_t cfg);
void gpio_write(uint32_t port, unsigned pin, int high);
void gpio_toggle(uint32_t port, unsigned pin);

/* The Blue Pill's green LED: PC13, lit when the pin is LOW. */
#define LED_PORT GPIOC_BASE
#define LED_PIN 13u
void led_init(void);
void led_set(int on);
void led_toggle(void);

#endif /* GPIO_H */
