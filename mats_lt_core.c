#include "mats_lt_core.h"

#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include "io.h"

#define ENOUGH_STRING_SIZE 100

#define MATS_LT_SET_COMMAND_FMT "*SET,%s,%s,"
#define MATS_LT_GET_COMMAND_FMT "*GET,%s,"
#define MATS_LT_RESTART_COMMAND "*RESTART\r"
#define MATS_LT_RESET_COMMAND "*RESET\r"
#define MATS_LT_UPGRADE_COMMAND "*UPGRADE\r"
#define MATS_LT_OK_RESPONSE_REGEX "#OK[\r\n]"
#define MATS_LT_OK_RESPONSE "#OK"

#define MATS_LT_ACK_RESPONSE_REGEX "#ACK[\r\n]"
#define MATS_LT_SENT_RESPONSE_REGEX "#SENT[\r\n]"
// ACOUSTIC_MODEM V1.0.11 TDMA,AUV
// ACOUSTIC_MODEM V1.0.11 SRC-DEST
#define MATS_LT_RESTART_RESPONSE_REGEX "ACOUSTIC_MODEM (V[^,]+) ([[:alnum:],-]+)[\r\n]"
#define MATS_LT_GET_RESPONSE_REGEX "#=([^\r\n]+)[\r\n]"

#define MATS_LT_SEND_SRC_DST_PKT_FMT "*TRA,%d,%d,%d,%s,"
#define MATS_LT_RECV_SRC_DST_PKT_REGEX "\\*RCV,([0-9]+),([0-9]+),([0-9]+),([[:xdigit:]]+),!([[:xdigit:]]{4})[\r\n]"

#define MATS_LT_PROTOCOL_PARAM_ADDR "0"
#define MATS_LT_BAUD_PARAM_ADDR "1"
#define MATS_LT_TIMEOUT_PARAM_ADDR "2"

#define MATS_LT_PROTOCOL_TDMA "TDMA"
#define MATS_LT_PROTOCOL_SRC_DEST "SRC-DEST"

#ifndef MATS_LT_RESTART_SLEEP_TIME_MS
#define MATS_LT_RESTART_SLEEP_TIME_MS 1000
#endif

#define MATS_LT_MAX_RESP_SIZE 127
#define MATS_LT_MAX_PL_SIZE 4
#define MATS_LT_CRC_SIZE 4

static int mats_lt_compute_crc(const char* cmd, char* crc_out) {
    int ret = -1;
    uint16_t crc = 0xFFFF;

    if (cmd[0] != '*') {
        goto finish;
    }
    const char* cmd_body = cmd + 1;

    for (const unsigned char* p = (const unsigned char*)cmd_body; *p != '\0' && *p != '!'; ++p) {
        crc ^= (uint16_t)(*p) << 8;
        for (int i = 0; i < 8; ++i) {
            if (crc & 0x8000) {
                crc = (uint16_t)((crc << 1) ^ 0x1021);
            } else {
                crc <<= 1;
            }
        }
    }

    if (snprintf(crc_out, 5, "%04X", crc) != 4) {
        goto finish;
    }

    ret = 0;

    finish:
    return ret;
}

static int mats_lt_add_crc(char* cmd) {
    int ret = -1;
    size_t cmd_len = strlen(cmd);
    if (cmd_len == 0) {
        goto finish;
    }
    if (mats_lt_compute_crc(cmd, cmd + cmd_len + 1) < 0) {
        goto finish;
    }
    cmd[cmd_len] = '!';
    strcat(cmd, "\r");
    ret = 1;

    finish:
    return ret;
}

static int mats_lt_send_cmd(dev_con_t* con, const char* cmd, char* resp_out, uint16_t max_len) {
    if (con == NULL || cmd == NULL || resp_out == NULL || max_len == 0) {
        goto error;
    }

    size_t cmd_len = strlen(cmd);
    if (io_tx(con, (const uint8_t*) cmd, cmd_len) != cmd_len) {
        return -1;
    }
    io_tx_drain(con);

    return io_rx_blocking(con, (uint8_t*) resp_out, max_len, 500);

    error:
    return -1;
}

static int mats_lt_send_get_cmd(dev_con_t* con, const char* param, char* resp_out, uint16_t max_len) {
    char get_protocol_cmd[ENOUGH_STRING_SIZE];
    int n = sprintf(get_protocol_cmd, MATS_LT_GET_COMMAND_FMT, param);
    if (n < 0) {
        goto error;
    }
    if (mats_lt_add_crc(get_protocol_cmd) < 0) {
        goto error;
    }
    return mats_lt_send_cmd(con, get_protocol_cmd, resp_out, max_len);

    error:
    return -1;
}

static int mats_lt_send_set_cmd(dev_con_t* con, const char* param, const char* val) {
    int ret = -1;

    char set_protocol_cmd[ENOUGH_STRING_SIZE];
    int n = snprintf(set_protocol_cmd, sizeof(set_protocol_cmd),
                 MATS_LT_SET_COMMAND_FMT,
                 param,
                 val);
    if (n < 0) {
        goto finish;
    }
    if (mats_lt_add_crc(set_protocol_cmd) < 0) {
        goto finish;
    }

    char resp[ENOUGH_STRING_SIZE] = {0};
    if (mats_lt_send_cmd(con, set_protocol_cmd, resp, sizeof(resp)) < 0) {
        goto finish;
    }
    if (strstr(resp, MATS_LT_OK_RESPONSE) != 0) {
        goto finish;
    }
    ret = 1;

    finish:
    return ret;
}

static int mats_lt_get_protocol(dev_con_t* con, mats_lt_protocols_t* p) {
    if (con == NULL || p == NULL) {
        goto error;
    }

    char resp[ENOUGH_STRING_SIZE] = {0};
    int n = mats_lt_send_get_cmd(con, MATS_LT_PROTOCOL_PARAM_ADDR, resp, ENOUGH_STRING_SIZE);
    if (n <= 0) {
        goto error;
    }
    if (strstr(resp, MATS_LT_PROTOCOL_TDMA) == 0) {
        *p = TDMA;
    } else if (strstr(resp, MATS_LT_PROTOCOL_SRC_DEST) == 0) {
        *p = SRC_DEST;
    } else {
        goto error;
    }

    return 1;

    error:
    return -1;
}

static int mats_lt_set_protocol(dev_con_t* con, mats_lt_protocols_t p) {
    int ret = -1;

    mats_lt_protocols_t old_p;
    if (mats_lt_get_protocol(con, &old_p) > 0 && old_p == p) {
        ret = 0; // Nothing changed
        goto finish;
    }

    const char* protocol_val = p == TDMA ? MATS_LT_PROTOCOL_TDMA : MATS_LT_PROTOCOL_SRC_DEST;
    if (mats_lt_send_set_cmd(con, MATS_LT_PROTOCOL_PARAM_ADDR, protocol_val) < 0) {
        goto finish;
    }

    ret = 1;

    finish:
    return ret;
}

dev_con_t* mats_lt_connect(const mats_lt_config_t* cfg) {
    dev_con_t* con = io_open_serial(cfg->port, cfg->baudrate);
    if (con == NULL) {
        return NULL;
    }

    // TODO: Set init config params
    int set_st = 0;
    if ((set_st = mats_lt_set_protocol(con, i_cfg->mats_lt.protocol)) < 0) {
        goto finish;
    }

    if (set_st != 0 && mats_lt_restart(fd) < 0) {
        res = -1;
        goto finish;
    }
    res = 1;

    finish:
    if (res < 0 && fd >= 0) {
        close(fd);
        fd = -1;
    }

    return ;

    error:
    if (con != NULL) {
        io_close(con);
    }
    return NULL;
}

