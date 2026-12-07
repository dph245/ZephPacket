/* SPDX-License-Identifier: MIT */
#ifndef ZP_ZEPHYR_CAD_TIMING_H
#define ZP_ZEPHYR_CAD_TIMING_H

#include <stdbool.h>
#include <stdint.h>

static inline bool zp_cad_edge_in_window(uint64_t edge_us, uint64_t start_upper_us,
                                         uint32_t minimum_us, uint64_t cutoff_us)
{
    return edge_us >= start_upper_us && edge_us - start_upper_us >= minimum_us &&
           edge_us <= cutoff_us;
}

static inline bool zp_cad_decision_in_window(uint64_t decision_upper_us, uint64_t dispatch_us,
                                             uint32_t decision_budget_us)
{
    return decision_upper_us >= dispatch_us &&
           decision_upper_us - dispatch_us <= decision_budget_us;
}

#endif
