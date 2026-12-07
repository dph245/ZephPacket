/* SPDX-License-Identifier: MIT */
#include "irq_snapshot.h"

/* Keep the register checks active in Release CTest too. */
#undef NDEBUG
#include <assert.h>

int main(void)
{
    assert(zp_sx1262_irq(ZP_CHIP_TX, true, 0x0000) == ZP_CHIP_IRQ_NONE);
    assert(zp_sx1262_irq(ZP_CHIP_TX, true, 0x0001) == ZP_CHIP_IRQ_TX_DONE_FLAG);
    assert(zp_sx1262_irq(ZP_CHIP_TX, true, 0x0200) == ZP_CHIP_IRQ_TIMEOUT_FLAG);
    assert(zp_sx1262_irq(ZP_CHIP_TX, true, 0x0201) == ZP_CHIP_IRQ_UNCERTAIN);
    assert(zp_sx1262_irq(ZP_CHIP_TX, false, 0x0001) == ZP_CHIP_IRQ_UNCERTAIN);
    assert(zp_sx1262_irq(ZP_CHIP_CAD, true, 0x0080) == ZP_CHIP_IRQ_CAD_CLEAR_FLAG);
    assert(zp_sx1262_irq(ZP_CHIP_CAD, true, 0x0180) == ZP_CHIP_IRQ_CAD_BUSY_FLAG);
    assert(zp_sx1262_irq(ZP_CHIP_CAD, true, 0x0100) == ZP_CHIP_IRQ_UNCERTAIN);
    assert(zp_sx1262_irq(ZP_CHIP_CAD, true, 0x0082) == ZP_CHIP_IRQ_UNCERTAIN);
    assert(zp_sx1262_irq(ZP_CHIP_TX, true, 0x0080) == ZP_CHIP_IRQ_UNCERTAIN);

    assert(zp_lr1110_irq(ZP_CHIP_TX, true, true, 0x0000) == ZP_CHIP_IRQ_NONE);
    assert(zp_lr1110_irq(ZP_CHIP_TX, true, true, 0x0004) == ZP_CHIP_IRQ_TX_DONE_FLAG);
    assert(zp_lr1110_irq(ZP_CHIP_TX, true, true, 0x0400) == ZP_CHIP_IRQ_TIMEOUT_FLAG);
    assert(zp_lr1110_irq(ZP_CHIP_TX, true, true, 0x0404) == ZP_CHIP_IRQ_UNCERTAIN);
    assert(zp_lr1110_irq(ZP_CHIP_TX, true, true, 0x400004) == ZP_CHIP_IRQ_UNCERTAIN);
    assert(zp_lr1110_irq(ZP_CHIP_TX, true, false, 0x0004) == ZP_CHIP_IRQ_UNCERTAIN);
    assert(zp_lr1110_irq(ZP_CHIP_TX, false, true, 0x0004) == ZP_CHIP_IRQ_UNCERTAIN);
    assert(zp_lr1110_irq(ZP_CHIP_CAD, true, true, 0x0100) == ZP_CHIP_IRQ_CAD_CLEAR_FLAG);
    assert(zp_lr1110_irq(ZP_CHIP_CAD, true, true, 0x0300) == ZP_CHIP_IRQ_CAD_BUSY_FLAG);
    assert(zp_lr1110_irq(ZP_CHIP_CAD, true, true, 0x0200) == ZP_CHIP_IRQ_UNCERTAIN);
    assert(zp_lr1110_irq(ZP_CHIP_CAD, true, true, 0x0108) == ZP_CHIP_IRQ_UNCERTAIN);
    assert(zp_lr1110_irq(ZP_CHIP_TX, true, true, 0x0100) == ZP_CHIP_IRQ_UNCERTAIN);
    return 0;
}
