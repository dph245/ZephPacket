/* SPDX-License-Identifier: MIT */
#include "rx_dispatch.h"

#include <string.h>

zephpacket_rx_classification zp_rx_dispatch(const uint8_t *frame, size_t length,
                                           bool phy_verified, uint8_t *dst, size_t capacity)
{
    zephpacket_rx_classification result = zephpacket_classify(frame, length, phy_verified);
    if (result.protocol == ZEPHPACKET_RX_MESHCORE) {
        if (!dst || length > capacity) {
            result.protocol = ZEPHPACKET_RX_NONE;
            result.reason = dst ? ZEPHPACKET_RX_BAD_LENGTH : ZEPHPACKET_RX_BAD_INPUT;
            return result;
        }
        memcpy(dst, frame, length);
    }
    return result;
}
