/* SPDX-License-Identifier: MIT */
#include <errno.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#define CONFIG_MULTITHREADING 1
#define K_MSEC(value) (value)
#define SPI_LOCK_ON 1U
#define SPI_HOLD_ON_CS 2U
#define NRF_SPIM_INT_END_MASK 1U
#define NRF_SPIM_INT_STARTED_MASK 2U
#define NRF_SPIM_EVENT_END 1U
#define NRF_SPIM_EVENT_STARTED 2U

struct device { void *data; };
struct spi_config { unsigned operation; };
struct spi_buf_set { uint8_t bytes[2]; };
struct k_sem { int ready; };
typedef void (*spi_callback_t)(void);
typedef struct { void *p_reg; } nrfx_spim_t;
struct spi_nrfx_common_data { nrfx_spim_t spim; };
struct spi_context { const struct spi_config *config; bool owned; unsigned signalled;
    const uint8_t *tx_buf; uint8_t *rx_buf; };
static void spim_evt_handler(const struct device *dev, int ret);
static void spi_nrfx_spim_common_transfer_stop(const struct device *dev);

#define CHECK(test) do { if (!(test)) { fprintf(stderr, "%s:%d: %s\n", \
    __FILE__, __LINE__, #test); return EXIT_FAILURE; } } while (0)

static struct {
    const struct device *dev;
    bool nss, running, pending_end, masked, late_callback;
    unsigned starts, aborts, pm, complete, extra_wait;
    int wait_mode;
    uint8_t last_write[2];
} bus;

static int spi_context_lock_timeout(struct spi_context *ctx, bool async, spi_callback_t cb,
                                    void *user, const struct spi_config *cfg, int timeout)
{
    if (ctx->owned)
        return -EBUSY;
    ctx->owned = true;
    return 0;
}
static void spi_context_buffers_setup(struct spi_context *ctx, const struct spi_buf_set *tx,
                                      const struct spi_buf_set *rx, unsigned frame)
{
    bus.complete = 0;
    ctx->tx_buf = tx->bytes;
}
static bool spi_context_tx_buf_on(const struct spi_context *ctx) { return !bus.complete; }
static bool spi_context_rx_buf_on(const struct spi_context *ctx) { return !bus.complete; }
static size_t spi_context_max_continuous_chunk(const struct spi_context *ctx)
{
    return bus.complete ? 0 : 2;
}
static void spi_context_update_tx(struct spi_context *ctx, int bytes, size_t count)
{
    bus.complete = 1;
}
static void spi_context_update_rx(struct spi_context *ctx, int bytes, size_t count) {}
static void spi_context_complete(struct spi_context *ctx, const struct device *dev, int status)
{
    ++ctx->signalled;
}
static int spi_context_wait_for_completion(struct spi_context *ctx)
{
    if (bus.wait_mode == 1) {
        bus.running = false;
        bus.pending_end = false;
        spim_evt_handler(bus.dev, 1); /* Raced timeout before thread could abort. */
        bus.wait_mode = 0;
        return -ETIMEDOUT;
    }
    if (bus.wait_mode == 2) {
        bus.running = false;
        bus.pending_end = false;
        spim_evt_handler(bus.dev, 1);
    }
    if (ctx->signalled) {
        --ctx->signalled;
        return 0;
    }
    ++bus.extra_wait;
    return -ETIMEDOUT;
}
static void spi_context_clear_completion(struct spi_context *ctx) { ctx->signalled = 0; }
static void spi_context_release(struct spi_context *ctx, int error)
{
    if (!(ctx->config->operation & SPI_LOCK_ON))
        ctx->owned = false;
}
static void spi_context_unlock_unconditionally(struct spi_context *ctx) { ctx->owned = false; }

static int pm_device_runtime_get(const struct device *dev)
{
    ++bus.pm;
    return 0;
}
static void pm_device_runtime_put(const struct device *dev) { --bus.pm; }
static int spi_nrfx_spim_common_configure(const struct device *dev, const struct spi_config *cfg)
{
    bus.complete = 0;
    return 0;
}
static void spi_nrfx_spim_common_wake_start(const struct device *dev,
                                           void (*handler)(const struct device *))
{
    handler(dev);
}
static void k_sem_reset(struct k_sem *sem) { sem->ready = 0; }
static void k_sem_give(struct k_sem *sem) { sem->ready = 1; }
static int k_sem_take(struct k_sem *sem, int timeout) { return sem->ready ? 0 : -ETIMEDOUT; }

static void spi_nrfx_spim_common_cs_set(const struct device *dev, const struct spi_config *cfg)
{
    bus.nss = true;
}
static void spi_nrfx_spim_common_cs_clear(const struct device *dev, const struct spi_config *cfg)
{
    bus.nss = false;
}
static void spi_nrfx_spim_common_transfer_start(const struct device *dev,
                                                const uint8_t *tx, size_t tx_len,
                                                uint8_t *rx, size_t rx_len)
{
    bus.running = true;
    bus.last_write[0] = tx[0];
    bus.last_write[1] = tx[1];
    ++bus.starts;
}
static void nrfx_spim_abort(nrfx_spim_t *spim)
{
    bus.running = false;
    bus.pending_end = bus.late_callback;
    ++bus.aborts;
}
static void nrfy_spim_int_disable(void *registers, unsigned events) {}
static void nrfy_spim_event_clear(void *registers, unsigned event)
{
    if (event == NRF_SPIM_EVENT_END)
        bus.pending_end = false;
}
static unsigned irq_lock(void)
{
    bus.masked = true;
    return 0;
}
static void irq_unlock(unsigned key)
{
    bus.masked = false;
    if (bus.pending_end) {
        bus.pending_end = false;
        spim_evt_handler(bus.dev, 1);
    }
}

/* DRIVER SOURCE */

int main(void)
{
    struct driver_data data = {0};
    const struct device dev = { &data };
    const struct spi_buf_set write = {{0x1d, 0}};
    const struct spi_buf_set standby = {{0x80, 0x00}};
    struct spi_config normal = {0};
    struct spi_config held = {SPI_HOLD_ON_CS | SPI_LOCK_ON};
    bus.dev = &dev;

    for (unsigned scenario = 0; scenario < 3; ++scenario) {
        struct spi_config *cfg = scenario == 0 ? &normal : &held;
        bus.late_callback = scenario == 1;
        bus.wait_mode = scenario == 2 ? 1 : 0;
        const unsigned aborts = bus.aborts;
        const unsigned prior_waits = bus.extra_wait;
        CHECK(transceive(&dev, cfg, &write, NULL, false, NULL, NULL) == -ETIMEDOUT);
        CHECK(!bus.nss);
        CHECK(!bus.running);
        CHECK(!bus.pending_end);
        CHECK(!data.ctx.owned);
        CHECK(data.ctx.signalled == 0);
        CHECK(bus.pm == 0);
        CHECK(bus.aborts == aborts + (scenario < 2));
        CHECK(bus.extra_wait == prior_waits + (scenario < 2));

        /* Next command models the SX126x SetStandby transaction. */
        const unsigned starts = bus.starts;
        bus.wait_mode = 2;
        CHECK(transceive(&dev, &normal, &standby, NULL, false, NULL, NULL) == 0);
        CHECK(bus.starts == starts + 1);
        CHECK(bus.last_write[0] == 0x80 && bus.last_write[1] == 0x00);
        CHECK(!bus.nss && !bus.running && !data.ctx.owned);
        CHECK(data.ctx.signalled == 0 && bus.pm == 0);
    }
    puts("SPIM timeout NSS release, callback races, and next SetStandby passed");
    return EXIT_SUCCESS;
}
