#include "gzll_common.h"
#include "gzll_glue.h"

#include <zephyr/devicetree.h>
#include <zephyr/init.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

#include <nrf_gzll.h>

#include <zmk/event_manager.h>
#include <zmk/events/position_state_changed.h>

LOG_MODULE_REGISTER(zmk_gzll_central, CONFIG_ZMK_LOG_LEVEL);

#define GZLL_NODE DT_COMPAT_GET_ANY_STATUS_OKAY(zmk_split_gzll)
#define GZLL_MAX_PIPES NRF_GZLL_CONST_PIPE_COUNT

struct gzll_rx_item {
    uint8_t source;
    uint8_t state;
    uint32_t position;
};

K_MSGQ_DEFINE(gzll_rx_msgq, sizeof(struct gzll_rx_item), CONFIG_ZMK_SPLIT_GZLL_RX_QUEUE_SIZE, 4);

static int8_t pipe_to_source[GZLL_MAX_PIPES];
static int16_t last_seq_by_pipe[GZLL_MAX_PIPES];

#define INIT_PIPE_MAP(node_id)                                                                     \
    pipe_to_source[DT_PROP(node_id, pipe)] = source_idx++;

static void init_pipe_mapping(void) {
    for (size_t i = 0; i < GZLL_MAX_PIPES; i++) {
        pipe_to_source[i] = -1;
        last_seq_by_pipe[i] = -1;
    }

    uint8_t source_idx = 0;
    DT_FOREACH_CHILD(DT_CHILD(GZLL_NODE, peripherals), INIT_PIPE_MAP);
}

static void gzll_rx_work_handler(struct k_work *work) {
    ARG_UNUSED(work);

    struct gzll_rx_item item;
    while (k_msgq_get(&gzll_rx_msgq, &item, K_NO_WAIT) == 0) {
        raise_zmk_position_state_changed((struct zmk_position_state_changed){
            .source = item.source,
            .position = item.position,
            .state = item.state != 0,
            .timestamp = k_uptime_get(),
        });
    }
}

K_WORK_DEFINE(gzll_rx_work, gzll_rx_work_handler);

void nrf_gzll_host_rx_data_ready(uint32_t pipe, nrf_gzll_host_rx_info_t rx_info) {
    ARG_UNUSED(rx_info);

    uint8_t buf[NRF_GZLL_CONST_MAX_PAYLOAD_LENGTH];
    uint32_t len = sizeof(buf);

    while (nrf_gzll_get_rx_fifo_packet_count(pipe) > 0) {
        len = sizeof(buf);
        if (!nrf_gzll_fetch_packet_from_rx_fifo(pipe, buf, &len)) {
            break;
        }

        if (pipe >= GZLL_MAX_PIPES || pipe_to_source[pipe] < 0) {
            continue;
        }

        if (len != sizeof(struct zmk_gzll_packet)) {
            continue;
        }

        const struct zmk_gzll_packet *pkt = (const struct zmk_gzll_packet *)buf;
        if (pkt->magic != ZMK_GZLL_PKT_MAGIC || pkt->type != ZMK_GZLL_PKT_POSITION) {
            continue;
        }

        if (last_seq_by_pipe[pipe] == (int16_t)pkt->seq) {
            continue;
        }
        last_seq_by_pipe[pipe] = (int16_t)pkt->seq;

        struct gzll_rx_item item = {
            .source = (uint8_t)pipe_to_source[pipe],
            .state = pkt->state,
            .position = pkt->position,
        };

        if (k_msgq_put(&gzll_rx_msgq, &item, K_NO_WAIT) == 0) {
            k_work_submit(&gzll_rx_work);
        }
    }
}

/* Unused Device-mode callbacks required by libgzll */
void nrf_gzll_device_tx_success(uint32_t pipe, nrf_gzll_device_tx_info_t tx_info) {
    ARG_UNUSED(pipe);
    ARG_UNUSED(tx_info);
}

void nrf_gzll_device_tx_failed(uint32_t pipe, nrf_gzll_device_tx_info_t tx_info) {
    ARG_UNUSED(pipe);
    ARG_UNUSED(tx_info);
}

void nrf_gzll_disabled(void) {
}

static int zmk_gzll_central_init(void) {
    init_pipe_mapping();

    if (!gzll_glue_init()) {
        LOG_ERR("gzll_glue_init failed");
        return -EIO;
    }

    if (!nrf_gzll_init(NRF_GZLL_MODE_HOST)) {
        LOG_ERR("nrf_gzll_init(HOST) failed");
        return -EIO;
    }

    if (!zmk_gzll_configure_from_dt()) {
        LOG_ERR("zmk_gzll_configure_from_dt failed");
        return -EINVAL;
    }

    if (!nrf_gzll_enable()) {
        LOG_ERR("nrf_gzll_enable failed");
        return -EIO;
    }

    LOG_INF("Gazell central (Host) initialized");
    return 0;
}

SYS_INIT(zmk_gzll_central_init, APPLICATION, CONFIG_APPLICATION_INIT_PRIORITY);
