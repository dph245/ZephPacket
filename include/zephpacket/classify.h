/* SPDX-License-Identifier: MIT */

#ifndef ZEPHPACKET_CLASSIFY_H
#define ZEPHPACKET_CLASSIFY_H

#include "zephpacket/ax25.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    ZEPHPACKET_RX_NONE = 0,
    ZEPHPACKET_RX_AX25,
    ZEPHPACKET_RX_MESHCORE,
} zephpacket_rx_protocol;

typedef enum {
    ZEPHPACKET_RX_OK = 0,
    ZEPHPACKET_RX_BAD_INPUT,
    ZEPHPACKET_RX_BAD_PHY_CRC,
    ZEPHPACKET_RX_BAD_LENGTH,
    ZEPHPACKET_RX_UNKNOWN_PREFIX,
    ZEPHPACKET_RX_UNKNOWN_MESH_TYPE,
    ZEPHPACKET_RX_BAD_MESH_PATH,
    ZEPHPACKET_RX_BAD_MESH_PAYLOAD,
    ZEPHPACKET_RX_BAD_AX25,
    ZEPHPACKET_RX_AMBIGUOUS,
} zephpacket_rx_reason;

typedef struct {
    zephpacket_rx_protocol protocol;
    zephpacket_rx_reason reason;
    ax25_result ax25_error; /* Meaningful for ZEPHPACKET_RX_BAD_AX25 only. */
} zephpacket_rx_classification;

/*
 * Inspect one complete LoRa payload. phy_crc_ok requires affirmative integrity
 * from the radio adapter. The result names at most one syntactically valid
 * protocol. MeshCore authentication, routing and state checks remain downstream.
 * No dispatch, allocation, mutation of data, or protocol callbacks occur here.
 */
zephpacket_rx_classification zephpacket_classify(const uint8_t *data, size_t length,
                                               bool phy_crc_ok);

#ifdef __cplusplus
}
#endif

#endif
