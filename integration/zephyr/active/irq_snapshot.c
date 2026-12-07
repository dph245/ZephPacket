/* SPDX-License-Identifier: MIT */
#include "irq_snapshot.h"

struct irq_layout {
    uint32_t tx_done;
    uint32_t timeout;
    uint32_t cad_done;
    uint32_t cad_detected;
};

static enum zp_chip_irq decode(const struct irq_layout *layout,
                               enum zp_chip_operation operation, uint32_t status)
{
    if (status == 0) {
        return ZP_CHIP_IRQ_NONE;
    }
    if (status == layout->timeout) {
        return ZP_CHIP_IRQ_TIMEOUT_FLAG;
    }
    if (operation == ZP_CHIP_TX && status == layout->tx_done) {
        return ZP_CHIP_IRQ_TX_DONE_FLAG;
    }
    if (operation == ZP_CHIP_CAD) {
        if (status == layout->cad_done) {
            return ZP_CHIP_IRQ_CAD_CLEAR_FLAG;
        }
        if (status == (layout->cad_done | layout->cad_detected)) {
            return ZP_CHIP_IRQ_CAD_BUSY_FLAG;
        }
    }
    return ZP_CHIP_IRQ_UNCERTAIN;
}

enum zp_chip_irq zp_sx1262_irq(enum zp_chip_operation operation, bool read_ok,
                              uint16_t status)
{
    static const struct irq_layout layout = {
        .tx_done = 1u << 0, .timeout = 1u << 9,
        .cad_done = 1u << 7, .cad_detected = 1u << 8,
    };
    return read_ok ? decode(&layout, operation, status) : ZP_CHIP_IRQ_UNCERTAIN;
}

enum zp_chip_irq zp_lr1110_irq(enum zp_chip_operation operation, bool read_ok,
                              bool no_reset, uint32_t status)
{
    static const struct irq_layout layout = {
        .tx_done = 1u << 2, .timeout = 1u << 10,
        .cad_done = 1u << 8, .cad_detected = 1u << 9,
    };
    return read_ok && no_reset ? decode(&layout, operation, status) : ZP_CHIP_IRQ_UNCERTAIN;
}
