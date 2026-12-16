#include "gzll_glue.h"

#include <zephyr/kernel.h>
#include <zephyr/drivers/clock_control.h>
#include <zephyr/drivers/clock_control/nrf_clock_control.h>
#include <zephyr/irq.h>
#include <zephyr/logging/log.h>

#include <nrf_gzll.h>

LOG_MODULE_REGISTER(gzll_glue, CONFIG_ZMK_LOG_LEVEL);

#define GZLL_TIMER_NODE DT_NODELABEL(timer2)
#define GZLL_TIMER_IRQn DT_IRQN(GZLL_TIMER_NODE)
#define GZLL_SWI_IRQn   SWI1_EGU1_IRQn

#define GZLL_PPI_CH0 17
#define GZLL_PPI_CH1 18
#define GZLL_PPI_CH2 19

/* Hardware resources required by libgzll.a (must match extern const in nrf_gzll.h) */
NRF_TIMER_Type * const nrf_gzll_timer = NRF_TIMER2;
const IRQn_Type nrf_gzll_timer_irqn = GZLL_TIMER_IRQn;
const IRQn_Type nrf_gzll_swi_irqn = GZLL_SWI_IRQn;

__typeof__(nrf_gzll_ppi_eep0) nrf_gzll_ppi_eep0 = (__typeof__(nrf_gzll_ppi_eep0))&NRF_PPI->CH[GZLL_PPI_CH0].EEP;
__typeof__(nrf_gzll_ppi_tep0) nrf_gzll_ppi_tep0 = (__typeof__(nrf_gzll_ppi_tep0))&NRF_PPI->CH[GZLL_PPI_CH0].TEP;
__typeof__(nrf_gzll_ppi_eep1) nrf_gzll_ppi_eep1 = (__typeof__(nrf_gzll_ppi_eep1))&NRF_PPI->CH[GZLL_PPI_CH1].EEP;
__typeof__(nrf_gzll_ppi_tep1) nrf_gzll_ppi_tep1 = (__typeof__(nrf_gzll_ppi_tep1))&NRF_PPI->CH[GZLL_PPI_CH1].TEP;
__typeof__(nrf_gzll_ppi_eep2) nrf_gzll_ppi_eep2 = (__typeof__(nrf_gzll_ppi_eep2))&NRF_PPI->CH[GZLL_PPI_CH2].EEP;
__typeof__(nrf_gzll_ppi_tep2) nrf_gzll_ppi_tep2 = (__typeof__(nrf_gzll_ppi_tep2))&NRF_PPI->CH[GZLL_PPI_CH2].TEP;
__typeof__(nrf_gzll_ppi_chen_msk_0_and_1) nrf_gzll_ppi_chen_msk_0_and_1 = (1UL << GZLL_PPI_CH0) | (1UL << GZLL_PPI_CH1);
__typeof__(nrf_gzll_ppi_chen_msk_2) nrf_gzll_ppi_chen_msk_2 = (1UL << GZLL_PPI_CH2);

void nrf_gzll_request_xosc(void) {
    /* HFCLK is started in gzll_glue_init() and kept active */
}

void nrf_gzll_release_xosc(void) {
}

void nrf_gzll_delay_us(uint32_t us) {
    k_busy_wait(us);
}

ISR_DIRECT_DECLARE(gzll_radio_isr) {
    nrf_gzll_radio_irq_handler();
    return 0;
}

ISR_DIRECT_DECLARE(gzll_timer_isr) {
    nrf_gzll_timer_irq_handler();
    return 0;
}

static void gzll_swi_isr(const void *arg) {
    ARG_UNUSED(arg);
    nrf_gzll_swi_irq_handler();
}

static int gzll_hfclk_start(void) {
    struct onoff_manager *clk_mgr = z_nrf_clock_control_get_onoff(CLOCK_CONTROL_NRF_SUBSYS_HF);
    if (!clk_mgr) {
        LOG_ERR("Failed to get HFCLK onoff manager");
        return -ENODEV;
    }

    struct onoff_client cli;
    sys_notify_init_spinwait(&cli.notify);
    int err = onoff_request(clk_mgr, &cli);
    if (err < 0) {
        LOG_ERR("HFCLK request failed: %d", err);
        return err;
    }

    while (sys_notify_fetch_result(&cli.notify, &err) == -EAGAIN) {
        k_busy_wait(10);
    }

    return err;
}

bool gzll_glue_init(void) {
    int err = gzll_hfclk_start();
    if (err < 0) {
        LOG_ERR("Could not start HFCLK (%d)", err);
        return false;
    }

    /* Radio & Timer ISRs must run at priority 0 per Nordic Gazell docs */
    IRQ_DIRECT_CONNECT(RADIO_IRQn, 0, gzll_radio_isr, IRQ_ZERO_LATENCY);
    IRQ_DIRECT_CONNECT(GZLL_TIMER_IRQn, 0, gzll_timer_isr, IRQ_ZERO_LATENCY);
    IRQ_CONNECT(GZLL_SWI_IRQn, 1, gzll_swi_isr, NULL, 0);

    irq_enable(RADIO_IRQn);
    irq_enable(GZLL_TIMER_IRQn);
    irq_enable(GZLL_SWI_IRQn);

    return true;
}
