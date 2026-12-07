/* SPDX-License-Identifier: MIT */
#ifndef ZP_ZEPHYR_OFFLINE_RADIO_H
#define ZP_ZEPHYR_OFFLINE_RADIO_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* One chip per candidate. Called only by its existing MeshCore executor. */
bool zp_offline_claim(const void *radio);
bool zp_offline_submit(const void *radio, const uint8_t *frame, size_t length);
struct zp_rx_observation;
size_t zp_offline_mesh_rx(const uint8_t *frame, size_t length, bool phy_verified,
                          uint8_t *dst, size_t capacity,
                          const struct zp_rx_observation *observation);

#ifdef __cplusplus
}
#endif
#endif
