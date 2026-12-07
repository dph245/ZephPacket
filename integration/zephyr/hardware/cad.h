/* SPDX-License-Identifier: MIT */
#ifndef ZP_ZEPHYR_CAD_H
#define ZP_ZEPHYR_CAD_H

#include <zephyr/device.h>

struct zp_hw_cad_ops {
    int (*prepare)(const struct device *dev);
    int (*trigger)(const struct device *dev);
    int (*snapshot)(const struct device *dev, uint32_t *irq);
    int (*stop)(const struct device *dev);
    int (*fence)(const struct device *dev);
    uint32_t done;
    uint32_t detected;
};

/* Called with the native driver's operation mutex held. The caller retains
 * ownership through the verdict and any RX rearm. Snapshot must establish
 * standby and an intact IRQ word. Fence clears IRQs and verifies DIO low. */
int zp_hw_cad_run(const struct device *dev, const struct zp_hw_cad_ops *ops, uint32_t timeout_ms,
                  bool *locked);
bool zp_hw_cad_edge(const struct device *dev);
void zp_hw_io_error(int cause, bool busy);
void zp_hw_mark_trigger(const struct device *dev);
void zp_hw_mark_command_done(const struct device *dev);
bool zp_hw_cad_command_allowed(const struct device *dev);

#endif
