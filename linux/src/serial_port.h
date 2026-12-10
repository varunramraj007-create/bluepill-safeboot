/*
 * serial_port.h - open a serial port (FTDI adapter or pseudo-terminal)
 * in raw mode, 115200 baud, 8 data bits, no parity, 1 stop bit.
 */
#ifndef SERIAL_PORT_H
#define SERIAL_PORT_H

#include <stddef.h>
#include <stdint.h>

#define SERIAL_BAUD 115200

/* Returns a file descriptor, or -1 with errno set. */
int serial_open(const char *path);

/* Wait up to timeout_ms for bytes. Returns how many were read (> 0),
 * 0 on timeout, -1 on error (e.g. the adapter was unplugged). */
int serial_read_timeout(int fd, uint8_t *buf, size_t max, int timeout_ms);

/* Write everything. Returns 0, or -1 on error. */
int serial_write_all(int fd, const uint8_t *buf, size_t len);

/* Throw away bytes that already arrived but nobody read yet. */
void serial_flush_input(int fd);

#endif /* SERIAL_PORT_H */
