/* SPDX-License-Identifier: MIT */
#ifndef ZP_ZEPHYR_RX_DISPATCH_H
#define ZP_ZEPHYR_RX_DISPATCH_H

#include "zephpacket/classify.h"

#ifdef __cplusplus
extern "C" {
#endif

/* MESHCORE means exactly length bytes were copied. Other results leave dst intact. */
zephpacket_rx_classification zp_rx_dispatch(const uint8_t *frame, size_t length,
                                           bool phy_verified, uint8_t *dst, size_t capacity);

#ifdef __cplusplus
}
#endif
#endif
