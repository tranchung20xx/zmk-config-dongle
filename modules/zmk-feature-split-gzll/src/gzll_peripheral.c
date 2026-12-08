#include "gzll_common.h"
#include "gzll_glue.h"

#include <zephyr/devicetree.h>
#include <zephyr/init.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

#include <nrf_gzll.h>

#include <zmk/event_manager.h>
#include <zmk/events/position_state_changed.h>

LOG_MODULE_REGISTER(zmk_gzll_peripheral, CONFIG_ZMK_LOG_LEVEL);

#define SELF_NODE DT_CHOSEN(zmk_gzll_self)
BUILD_ASSERT(DT_NODE_EXISTS(SELF_NODE), "Missing chosen { zmk,gzll-self = ...; } in Devicetree");

static const uint32_t self_pipe = DT_PROP(SELF_NODE, pipe);
static uint8_t tx_seq;

static int gzll_peripheral_listener(const zmk_event_t *eh) {
    const struct zmk_position_state_changed *ev = as_zmk_position_state_changed(eh);
    if (!ev) {
        return ZMK_EV_EVENT_BUBBLE;
    }

    struct zmk_gzll_packet pkt = {
        .magic = ZMK_GZLL_PKT_MAGIC,
        .type = ZMK_GZLL_PKT_POSITION,
        .seq = ++tx_seq,
        .state = ev->state ? 1 : 0,
        .position = ev->position,
    };

    if (!nrf_gzll_add_packet_to_tx_fifo(self_pipe, (const uint8_t *)&pkt, sizeof(pkt))) {
        LOG_WRN("Gazell TX FIFO full on pipe %u (pos %u)", self_pipe, ev->position);
    }

    return ZMK_EV_EVENT_BUBBLE;
}

ZMK_LISTENER(zmk_gzll_peripheral, gzll_peripheral_listener);
ZMK_SUBSCRIPTION(zmk_gzll_peripheral, zmk_position_state_changed);

void nrf_gzll_device_tx_success(uint32_t pipe, nrf_gzll_device_tx_info_t tx_info) {
    ARG_UNUSED(pipe);
    ARG_UNUSED(tx_info);
}

void nrf_gzll_device_tx_failed(uint32_t pipe, nrf_gzll_device_tx_info_t tx_info) {
    ARG_UNUSED(tx_info);
    LOG_WRN("Gazell TX failed on pipe %u", pipe);
}

/* Unused Host-mode callback required by libgzll */
void nrf_gzll_host_rx_data_ready(uint32_t pipe, nrf_gzll_host_rx_info_t rx_info) {
    ARG_UNUSED(pipe);
    ARG_UNUSED(rx_info);
}

void nrf_gzll_disabled(void) {
}

static int zmk_gzll_peripheral_init(void) {
    if (!gzll_glue_init()) {
        LOG_ERR("gzll_glue_init failed");
        return -EIO;
    }

    if (!nrf_gzll_init(NRF_GZLL_MODE_DEVICE)) {
        LOG_ERR("nrf_gzll_init(DEVICE) failed");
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

    LOG_INF("Gazell peripheral (Device) initialized on pipe %u", self_pipe);
    return 0;
}

SYS_INIT(zmk_gzll_peripheral_init, APPLICATION, CONFIG_APPLICATION_INIT_PRIORITY);
