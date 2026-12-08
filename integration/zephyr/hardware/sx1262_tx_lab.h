/* SPDX-License-Identifier: MIT */
#ifndef ZP_ZEPHYR_SX1262_TX_LAB_H
#define ZP_ZEPHYR_SX1262_TX_LAB_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

struct device;

#define ZP_LAB_CHIP_TIMEOUT_MS 520U

#ifdef __cplusplus
extern "C" {
#endif

/* Only the physical companion UART text console calls this entry point. */
bool zp_lab_console(const char *line);

/* One synchronous operation session, under the existing native radio mutex. */
int zp_hw_lab_open(const struct device *dev);
bool zp_hw_lab_close(const struct device *dev, bool ready);
int zp_hw_lab_cad(const struct device *dev, uint32_t budget_us, uint64_t dispatch_us);
int zp_hw_lab_standby(const struct device *dev);
int zp_hw_lab_mask_dio(const struct device *dev);
int zp_hw_lab_clear(const struct device *dev);
int zp_hw_lab_restore_rx(const struct device *dev);
int zp_hw_lab_read_irq(const struct device *dev, uint32_t *irq);
int zp_hw_lab_start(const struct device *dev, const uint8_t *frame, size_t length);
bool zp_hw_lab_profile(const struct device *dev);

/* Called at the physical HAL gate and from the GPIO ISR respectively. */
bool zp_lab_consume_trigger(const struct device *dev, const uint8_t *params, size_t length);
bool zp_lab_capture_tx(const struct device *dev);

#ifdef __cplusplus
}
#endif
#endif
