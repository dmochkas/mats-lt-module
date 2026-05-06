#pragma once

#include <stdint.h>

#define POSIX_PLATFORM

#ifdef POSIX_PLATFORM
typedef char* dev_open_addr_t;

#endif

typedef struct dev_con dev_con_t;

#define IO_TX_BLOCKING_TIMEOUT_ERR (-2)
#define IO_TX_BLOCKING_INTERNAL_ERR (-3)

dev_con_t* io_open_serial(dev_open_addr_t open_addr, int baudrate);

int io_rx(const dev_con_t* con, uint8_t* bytes, int n);

int io_rx_blocking(const dev_con_t* con, uint8_t* bytes, int n, int timeout_ms);

int io_tx(const dev_con_t* con, const uint8_t* bytes, int n);

int io_tx_blocking(const dev_con_t* con, const uint8_t* bytes, int n, int timeout_ms);

int io_tx_drain(const dev_con_t* con);

void io_close(dev_con_t* con);