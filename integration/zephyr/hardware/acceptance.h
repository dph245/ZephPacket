/* SPDX-License-Identifier: MIT */
#ifndef ZP_ZEPHYR_ACCEPTANCE_H
#define ZP_ZEPHYR_ACCEPTANCE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

struct device;
bool zp_hw_rx_needs_config(const struct device *dev);

struct zp_rx_observation {
    int64_t uptime_ms;
    int16_t rssi_dbm;
    int8_t snr_x4;
};

#if ZP_RX_ACCEPTANCE
void zp_acceptance_start(void);
void zp_acceptance_ax25(const uint8_t *data, size_t length,
                        const struct zp_rx_observation *observation);
void zp_acceptance_bad_ax25_fcs(const uint8_t *data, size_t length,
                                const struct zp_rx_observation *observation);
#endif

#ifdef __cplusplus
}
#endif
#endif
