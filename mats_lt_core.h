#pragma once

#include <stdint.h>

#include "io.h"

typedef enum mats_lt_protocols {
    TDMA, SRC_DEST
} mats_lt_protocols_t;

typedef struct mats_lt_config {
    char* port;
    int baudrate;
    mats_lt_protocols_t protocol;
    uint8_t id; // Local address
} mats_lt_config_t;

typedef struct mats_lt_con mats_lt_con_t;

dev_con_t* mats_lt_connect(const mats_lt_config_t* cfg);

void mats_lt_disconnect(const mats_lt_con_t* con);