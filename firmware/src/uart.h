/*
 * uart.h - USART1 on PA9 (TX) / PA10 (RX), polling, 8N1.
 * Wire the FTDI: FTDI RX <- PA9, FTDI TX -> PA10, GND <-> GND.
 */
#ifndef UART_H
#define UART_H

#include <stddef.h>
#include <stdint.h>

void uart_init(uint32_t baud);  /* call after the clock is set up */
void uart_deinit(void);         /* back to reset state (before a jump) */
void uart_write(const uint8_t *data, size_t len);
int uart_try_read(uint8_t *byte); /* 1 if a byte was waiting */
void uart_flush(void);            /* wait until the last byte left */
void uart_puts(const char *s);
void uart_put_u32(uint32_t value);
void uart_put_version(uint32_t version); /* "1.2.3" */

#endif /* UART_H */
