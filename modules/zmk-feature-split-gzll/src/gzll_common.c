#include "gzll_common.h"

#include <zephyr/devicetree.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/util.h>

#include <nrf_gzll.h>

LOG_MODULE_REGISTER(zmk_gzll_common, CONFIG_ZMK_LOG_LEVEL);

#define GZLL_NODE DT_COMPAT_GET_ANY_STATUS_OKAY(zmk_split_gzll)

BUILD_ASSERT(DT_NODE_EXISTS(GZLL_NODE), "Missing zmk,split-gzll node in Devicetree");
BUILD_ASSERT(sizeof(struct zmk_gzll_packet) <= NRF_GZLL_CONST_MAX_PAYLOAD_LENGTH,
             "zmk_gzll_packet exceeds Gazell 32-byte max payload");

static nrf_gzll_tx_power_t map_tx_power(int32_t dbm) {
    switch (dbm) {
    case 8:
        return NRF_GZLL_TX_POWER_8_DBM;
    case 4:
        return NRF_GZLL_TX_POWER_4_DBM;
    case 0:
        return NRF_GZLL_TX_POWER_0_DBM;
    case -4:
        return NRF_GZLL_TX_POWER_N4_DBM;
    case -8:
        return NRF_GZLL_TX_POWER_N8_DBM;
    case -12:
        return NRF_GZLL_TX_POWER_N12_DBM;
    case -16:
        return NRF_GZLL_TX_POWER_N16_DBM;
    case -20:
        return NRF_GZLL_TX_POWER_N20_DBM;
    default:
        return NRF_GZLL_TX_POWER_0_DBM;
    }
}

static nrf_gzll_datarate_t map_datarate(int32_t kbps) {
    switch (kbps) {
    case 1000:
        return NRF_GZLL_DATARATE_1MBIT;
    case 2000:
    default:
        return NRF_GZLL_DATARATE_2MBIT;
    }
}

#define CONFIGURE_PERIPHERAL_PIPE(node_id)                                                         \
    do {                                                                                           \
        uint32_t pipe = DT_PROP(node_id, pipe);                                                    \
        uint8_t prefix = (uint8_t)DT_PROP(node_id, prefix);                                        \
        if (!nrf_gzll_set_address_prefix_byte(pipe, prefix)) {                                     \
            LOG_ERR("Failed to set prefix 0x%02x for pipe %u", prefix, pipe);                      \
            return false;                                                                          \
        }                                                                                          \
    } while (0);

bool zmk_gzll_configure_from_dt(void) {
    const uint8_t base_bytes[] = DT_PROP(GZLL_NODE, base_address);
    BUILD_ASSERT(sizeof(base_bytes) == 4, "base-address must be 4 bytes");

    uint32_t base_addr = ((uint32_t)base_bytes[0] << 24) | ((uint32_t)base_bytes[1] << 16) |
                         ((uint32_t)base_bytes[2] << 8) | (uint32_t)base_bytes[3];

    if (!nrf_gzll_set_base_address_0(base_addr) || !nrf_gzll_set_base_address_1(base_addr)) {
        LOG_ERR("Failed to set Gazell base address");
        return false;
    }

    uint8_t channels[] = DT_PROP(GZLL_NODE, channels);
    if (!nrf_gzll_set_channel_table(channels, ARRAY_SIZE(channels))) {
        LOG_ERR("Failed to set Gazell channel table");
        return false;
    }

    if (!nrf_gzll_set_tx_power(map_tx_power(DT_PROP(GZLL_NODE, tx_power_dbm)))) {
        LOG_WRN("Failed to set Gazell TX power, falling back to 4 dBm");
        if (!nrf_gzll_set_tx_power(NRF_GZLL_TX_POWER_4_DBM)) {
            LOG_ERR("Failed to set Gazell TX power");
            return false;
        }
    }

    if (!nrf_gzll_set_datarate(map_datarate(DT_PROP(GZLL_NODE, bitrate_kbps)))) {
        LOG_ERR("Failed to set Gazell datarate");
        return false;
    }

    uint32_t max_attempts = DT_PROP_OR(GZLL_NODE, max_tx_attempts, CONFIG_ZMK_SPLIT_GZLL_MAX_TX_ATTEMPTS);
    nrf_gzll_set_max_tx_attempts(max_attempts);

    DT_FOREACH_CHILD(DT_CHILD(GZLL_NODE, peripherals), CONFIGURE_PERIPHERAL_PIPE);

    return true;
}
