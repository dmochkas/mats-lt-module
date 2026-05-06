#include "io.h"

#include <unistd.h>
#include <malloc.h>
#include <fcntl.h>
#include <termios.h>
#include <poll.h>
#include <errno.h>

typedef struct dev_con {
    int fd;
} dev_con_t;

dev_con_t* io_open_serial(char *port, int baudrate) {
    dev_con_t* con = malloc(sizeof(dev_con_t));

    int fd = open(port, O_RDWR | O_NOCTTY | O_NONBLOCK);
    if (fd == -1) {
        return NULL;
    }

    struct termios options;
    tcgetattr(fd, &options);

    cfsetispeed(&options, baudrate);
    cfsetospeed(&options, baudrate);
    options.c_cflag &= ~PARENB;
    options.c_cflag &= ~CSTOPB;
    options.c_cflag &= ~CSIZE;
    options.c_cflag |= CS8;
    options.c_cflag |= (CLOCAL | CREAD);
    options.c_lflag &= ~(ICANON | ECHO | ECHOE | ISIG);
    options.c_iflag &= ~(IXON | IXOFF | IXANY);
    options.c_oflag &= ~OPOST;

    tcsetattr(fd, TCSANOW, &options);
    tcflush(fd, TCIOFLUSH);

    con->fd = fd;
    return con;
}

int io_rx(const dev_con_t* con, uint8_t* bytes, int n) {
    return (int) read(con->fd, bytes, n);
}

int io_rx_blocking(const dev_con_t* con, uint8_t* bytes, int n, int timeout_ms) {
    if (n <= 0) {
        return 0;
    }

    struct pollfd pfd = {
        .fd = con->fd,
        .events = POLLIN,
        .revents = 0,
    };

    int received = 0;
    while (received < n) {
        int poll_st;
        do {
            poll_st = poll(&pfd, 1, timeout);
        } while (poll_st < 0 && errno == EINTR);

        if (poll_st == 0) {
            return IO_TX_BLOCKING_TIMEOUT_ERR;
        }
        if (poll_st < 0) {
            return IO_TX_BLOCKING_INTERNAL_ERR;
        }
        if ((pfd.revents & (POLLERR | POLLHUP | POLLNVAL)) != 0) {
            return IO_TX_BLOCKING_INTERNAL_ERR;
        }
        if ((pfd.revents & POLLIN) == 0) {
            continue;
        }

        ssize_t read_st;
        do {
            read_st = read(con->fd, bytes + received, (size_t) (n - received));
        } while (read_st < 0 && errno == EINTR);

        if (read_st < 0) {
            if (errno == EAGAIN || errno == EWOULDBLOCK) {
                continue;
            }
            return IO_TX_BLOCKING_INTERNAL_ERR;
        }

        received += (int) read_st;
    }

    return received;
}

int io_tx(const dev_con_t* con, const uint8_t* bytes, int n) {
    return (int) write(con->fd, bytes, n);
}

int io_tx_blocking(const dev_con_t* con, const uint8_t* bytes, int n, int timeout) {
    if (n <= 0) {
        return 0;
    }

    struct pollfd pfd = {
        .fd = con->fd,
        .events = POLLOUT,
        .revents = 0,
    };

    int sent = 0;
    while (sent < n) {
        int poll_st;
        do {
            poll_st = poll(&pfd, 1, timeout);
        } while (poll_st < 0 && errno == EINTR);

        if (poll_st == 0) {
            return IO_TX_BLOCKING_TIMEOUT_ERR;
        }
        if (poll_st < 0) {
            return IO_TX_BLOCKING_INTERNAL_ERR;
        }
        if ((pfd.revents & (POLLERR | POLLHUP | POLLNVAL)) != 0) {
            return IO_TX_BLOCKING_INTERNAL_ERR;
        }
        if ((pfd.revents & POLLOUT) == 0) {
            continue;
        }

        ssize_t write_st;
        do {
            write_st = write(con->fd, bytes + sent, (size_t) (n - sent));
        } while (write_st < 0 && errno == EINTR);

        if (write_st < 0) {
            if (errno == EAGAIN || errno == EWOULDBLOCK) {
                continue;
            }
            return IO_TX_BLOCKING_INTERNAL_ERR;
        }

        sent += (int) write_st;
    }

    return sent;
}

int io_tx_drain(const dev_con_t* con) {
    return tcdrain(con->fd);
}

void io_close(dev_con_t* con) {
    close(con->fd);
    free(con);
}