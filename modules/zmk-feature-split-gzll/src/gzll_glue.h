#pragma once

#include <stdbool.h>

/**
 * @brief Initialize HFCLK and connect Zephyr interrupts for nrf_gzll.
 * @return true on success, false on failure.
 */
bool gzll_glue_init(void);
