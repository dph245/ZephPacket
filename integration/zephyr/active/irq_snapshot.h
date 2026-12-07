/* SPDX-License-Identifier: MIT */
#ifndef ZP_ACTIVE_IRQ_SNAPSHOT_H
#define ZP_ACTIVE_IRQ_SNAPSHOT_H

#include <stdbool.h>
#include <stdint.h>

enum zp_chip_irq {
    ZP_CHIP_IRQ_NONE,
    ZP_CHIP_IRQ_UNCERTAIN,
    ZP_CHIP_IRQ_TIMEOUT_FLAG,
    ZP_CHIP_IRQ_TX_DONE_FLAG,
    ZP_CHIP_IRQ_CAD_CLEAR_FLAG,
    ZP_CHIP_IRQ_CAD_BUSY_FLAG,
};

enum zp_chip_operation {
    ZP_CHIP_CAD,
    ZP_CHIP_TX,
};

/* Decode a simulated IRQ status in the context of a single commanded operation.
 * Positive flags require separate token, clock, and physical timing evidence.
 */
enum zp_chip_irq zp_sx1262_irq(enum zp_chip_operation operation, bool read_ok,
                              uint16_t status);
enum zp_chip_irq zp_lr1110_irq(enum zp_chip_operation operation, bool read_ok,
                              bool no_reset, uint32_t status);

#endif
