/*
 * serial_port.c - termios setup. "Raw" mode means the Linux TTY layer
 * does not touch the bytes: no line editing, no CR/LF translation, no
 * Ctrl-C handling. Essential for a binary protocol: 0x03 is just a byte.
 */
#include "serial_port.h"

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <termios.h>
#include <unistd.h>

int serial_open(const char *path)
{
    int fd = open(path, O_RDWR | O_NOCTTY | O_CLOEXEC);
    if (fd < 0) {
        return -1;
    }
    struct termios tio;
    if (tcgetattr(fd, &tio) != 0) {
        int saved = errno;
        close(fd);
        errno = saved;
        return -1;
    }
    cfmakeraw(&tio);
    tio.c_cflag |= CLOCAL | CREAD; /* ignore modem lines, enable receiver */
    tio.c_cflag &= ~(CSTOPB | CRTSCTS);
    tio.c_cc[VMIN] = 0;  /* read() returns whatever is there... */
    tio.c_cc[VTIME] = 0; /* ...without waiting; poll() does the waiting */
    cfsetispeed(&tio, B115200);
    cfsetospeed(&tio, B115200);
    if (tcsetattr(fd, TCSANOW, &tio) != 0) {
        int saved = errno;
        close(fd);
        errno = saved;
        return -1;
    }
    return fd;
}

int serial_read_timeout(int fd, uint8_t *buf, size_t max, int timeout_ms)
{
    struct pollfd pfd = {.fd = fd, .events = POLLIN};
    int ready;
    do {
        ready = poll(&pfd, 1, timeout_ms);
    } while (ready < 0 && errno == EINTR);

    if (ready <= 0) {
        return ready; /* 0 = timeout, -1 = error */
    }
    if (pfd.revents & (POLLERR | POLLNVAL)) {
        return -1;
    }
    ssize_t n = read(fd, buf, max);
    if (n == 0 && (pfd.revents & POLLHUP)) {
        return -1; /* other end gone */
    }
    if (n < 0) {
        return (errno == EAGAIN || errno == EINTR) ? 0 : -1;
    }
    return (int)n;
}

int serial_write_all(int fd, const uint8_t *buf, size_t len)
{
    while (len > 0) {
        ssize_t n = write(fd, buf, len);
        if (n < 0) {
            if (errno == EINTR) {
                continue;
            }
            return -1;
        }
        buf += n;
        len -= (size_t)n;
    }
    return 0;
}

void serial_flush_input(int fd)
{
    tcflush(fd, TCIFLUSH);
}
