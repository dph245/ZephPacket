/* SPDX-License-Identifier: MIT */
#ifndef ZEPHPACKET_RADIO_DIAGNOSTIC_H
#define ZEPHPACKET_RADIO_DIAGNOSTIC_H

#include <stdint.h>

enum zp_diag_kind {
    ZP_DIAG_QUEUED, ZP_DIAG_DUTY_WAIT, ZP_DIAG_CAD_START, ZP_DIAG_CAD_CLEAR,
    ZP_DIAG_CAD_BUSY, ZP_DIAG_CAD_ERROR, ZP_DIAG_CAD_TIMEOUT, ZP_DIAG_SPI_ERROR,
    ZP_DIAG_BUSY_ERROR, ZP_DIAG_DEADLINE, ZP_DIAG_IRQ_DROPPED, ZP_DIAG_IRQ_DUPLICATE,
    ZP_DIAG_IRQ_LATE, ZP_DIAG_TX_HANDOFF, ZP_DIAG_TX_STARTED, ZP_DIAG_TX_DONE,
    ZP_DIAG_NOT_SENT, ZP_DIAG_UNKNOWN, ZP_DIAG_QUIET, ZP_DIAG_RECOVERY,
    ZP_DIAG_LOCKED, ZP_DIAG_SUBMIT_REFUSED, ZP_DIAG_IRQ_CAPTURED, ZP_DIAG_CAD_COMMAND_DONE,
    ZP_DIAG_STANDBY, ZP_DIAG_CAD_HANDOFF, ZP_DIAG_CAD_IRQ_STATUS, ZP_DIAG_KIND_COUNT,
};

enum zp_diag_operation {
    ZP_DIAG_IDLE, ZP_DIAG_CAD, ZP_DIAG_TX, ZP_DIAG_RX, ZP_DIAG_CONFIG,
};

/* ID 0 means no admitted job. A token identifies an attempt in the indicated
 * operation. Native CAD probes use their own token sequence and ID 0. */
struct zp_diag_record {
    uint64_t time_us;
    uint64_t id;
    uint64_t token;
    uint32_t reserved_us;
    uint32_t charged_us;
    int32_t cause;
    uint16_t kind;
    uint16_t operation;
};

/* Optional observer runs inline on the serialized manager executor. It must
 * have bounded execution time and must not call the manager again. */
typedef void (*zp_diag_observer)(const struct zp_diag_record *record);

#endif
