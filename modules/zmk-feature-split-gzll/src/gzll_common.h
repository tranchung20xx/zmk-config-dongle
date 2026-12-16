#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <zephyr/toolchain.h>

#define ZMK_GZLL_PKT_MAGIC 0x47 /* 'G' */

enum zmk_gzll_pkt_type {
    ZMK_GZLL_PKT_POSITION = 1,
    ZMK_GZLL_PKT_BATTERY = 2,
    ZMK_GZLL_PKT_HEARTBEAT = 3,
};

/* Compact <= 32-byte packet matching NRF_GZLL_CONST_MAX_PAYLOAD_LENGTH */
struct zmk_gzll_packet {
    uint8_t magic;
    uint8_t type;
    uint8_t seq;
    uint8_t state;
    uint32_t position;
} __packed;

/**
 * @brief Apply Devicetree (zmk,split-gzll) radio, channel, and address settings.
 * @return true on success, false on failure.
 */
bool zmk_gzll_configure_from_dt(void);
