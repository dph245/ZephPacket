/* SPDX-License-Identifier: MIT */
#ifndef ZP_ZEPHYR_CAD_H
#define ZP_ZEPHYR_CAD_H

#include <zephyr/device.h>
#include <zephyr/drivers/gpio.h>

struct zp_hw_cad_ops {
    int (*prepare)(const struct device *dev);
    int (*trigger)(const struct device *dev);
    int (*read_irq)(const struct device *dev, uint32_t *irq, bool *standby);
    int (*standby)(const struct device *dev);
    int (*verify_standby)(const struct device *dev);
    int (*disarm)(const struct device *dev);
    int (*fence)(const struct device *dev);
    /* Optional recovery for explicit configuration, under the operation mutex. */
    int (*config_recover)(const struct device *dev);
    uint32_t (*minimum_us)(const struct device *dev);
    uint32_t done;
    uint32_t detected;
};

/* The native executor holds the chip's operation mutex. A valid IRQ read
 * survives a separate mode/status failure. Disarm disables DIO. Fence clears IRQs and verifies DIO low. The caller latches a lockout until
 * successful reconfiguration if completion cannot establish readiness. */
int zp_hw_cad_run(const struct device *dev, const struct zp_hw_cad_ops *ops, uint32_t budget_us,
                  uint64_t dispatch_us, bool *locked);
int zp_hw_cad_recover(const struct device *dev, const struct zp_hw_cad_ops *ops);
void zp_hw_lr1110_reset_seen(uint8_t reset);
void zp_hw_lr1110_irq_lost(int cause);
bool zp_hw_cad_edge(const struct device *dev);
void zp_hw_io_error(int cause, bool busy);
int zp_hw_refuse_tx(void);
int zp_hw_dio_arm(const struct gpio_dt_spec *dio);
bool zp_hw_mark_trigger(const struct device *dev);
void zp_hw_mark_command_done(const struct device *dev);
bool zp_hw_cad_command_allowed(const struct device *dev);

#endif
