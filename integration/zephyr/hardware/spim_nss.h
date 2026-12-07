/* SPDX-License-Identifier: Apache-2.0 */
#ifndef ZEPHYR_ZEPHPACKET_SPIM_NSS_H_
#define ZEPHYR_ZEPHPACKET_SPIM_NSS_H_

#include <zephyr/drivers/spi.h>

/* Synchronous transaction with the HAL's GPIO NSS. The controller owns the
 * bus across both GPIO edges and abort. With no buffers, pulse NSS for wake. */
int zp_nrfx_spim_manual_nss(const struct device *dev, const struct spi_config *cfg,
			   const struct gpio_dt_spec *nss,
			   const struct spi_buf_set *tx, const struct spi_buf_set *rx);

#endif
