/* SPDX-License-Identifier: MIT */
#include <errno.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CONFIG_MULTITHREADING 1
#define K_MSEC(value) (value)
#define K_NO_WAIT 0
#define LOG_ERR(...) ((void)0)
#define LOG_WRN(...) ((void)0)
#define LR11XX_HAL_STATUS_OK 0
#define LR11XX_HAL_STATUS_ERROR 1
#define SPI_LOCK_ON 1U
#define SPI_HOLD_ON_CS 2U
#define NRF_SPIM_INT_END_MASK 1U
#define NRF_SPIM_INT_STARTED_MASK 2U
#define NRF_SPIM_EVENT_END 1U
#define NRF_SPIM_EVENT_STARTED 2U
#define NRF_SPIM_IS_320MHZ_SPIM(reg) false

struct device { void *data; const void *config; };
struct gpio_dt_spec { const struct device *port; unsigned pin; };
struct spi_config {
    unsigned operation;
    struct { bool cs_is_gpio; struct gpio_dt_spec gpio; unsigned delay; } cs;
};
struct spi_buf { void *buf; size_t len; };
struct spi_buf_set { const struct spi_buf *buffers; size_t count; };
struct k_sem { int ready; };
typedef void (*spi_callback_t)(void);
typedef struct { int unused; } NRF_SPIM_Type;
typedef struct { NRF_SPIM_Type *p_reg; } nrfx_spim_t;
struct spi_nrfx_common_data { nrfx_spim_t spim; };
struct spi_context {
    const struct spi_config *config, *owner;
    bool owned;
    unsigned signalled;
    int status;
    const uint8_t *tx_buf;
    uint8_t *rx_buf;
};
typedef int lr11xx_hal_status_t;
struct lr11xx_hal_context {
    const struct device *spi_dev;
    struct spi_config spi_cfg;
    struct gpio_dt_spec nss;
    bool radio_is_sleeping;
};
static int driver_api_transceive(const struct device *dev, const struct spi_config *cfg,
                                 const struct spi_buf_set *tx, const struct spi_buf_set *rx);
static const struct { __typeof__(&driver_api_transceive) transceive; } spi_api = {
    driver_api_transceive,
};
#define DEVICE_API_GET(class, dev) (&spi_api)
static void spim_evt_handler(const struct device *dev, int ret);
static void spi_nrfx_spim_common_transfer_stop(const struct device *dev);

#define CHECK(test) do { if (!(test)) { fprintf(stderr, "%s:%d: %s\n", \
    __FILE__, __LINE__, #test); return EXIT_FAILURE; } } while (0)

static struct {
    const struct device *dev;
    bool nss, enabled, running, pending_end, masked, late_callback;
    bool late_dispatch, fail_deassert, fail_assert, try_during_select, try_at_unlock;
    bool active_at_unlock, unsafely_started;
    unsigned starts, aborts, pm, complete, extra_wait, pulse_us, refusals;
    int wait_mode, competition, last_error;
    uint8_t last_write[2];
} bus;

static const struct spi_config unselected = {0};
static const uint8_t competitor_command[] = {0x12, 0x34};
static const struct spi_buf competitor_buf = {(void *)competitor_command, 2};
static const struct spi_buf_set competitor_tx = {&competitor_buf, 1};

static int spi_context_lock_fresh_timeout(struct spi_context *ctx, bool async, spi_callback_t cb,
                                    void *user, const struct spi_config *cfg, int timeout)
{
    if (ctx->owned)
        return -EBUSY;
    ctx->owned = true;
    ctx->owner = cfg;
    return 0;
}
static int spi_context_lock_timeout(struct spi_context *ctx, bool async, spi_callback_t cb,
                                    void *user, const struct spi_config *cfg, int timeout)
{
    if (ctx->owned && ctx->owner == cfg && (cfg->operation & SPI_LOCK_ON))
        return 0;
    return spi_context_lock_fresh_timeout(ctx, async, cb, user, cfg, timeout);
}
static bool spi_context_configured(struct spi_context *ctx, const struct spi_config *cfg)
{
    return ctx->config == cfg;
}
static void spi_context_buffers_setup(struct spi_context *ctx, const struct spi_buf_set *tx,
                                      const struct spi_buf_set *rx, unsigned frame)
{
    bus.complete = 0;
    ctx->tx_buf = tx ? tx->buffers[0].buf : NULL;
    ctx->rx_buf = rx ? rx->buffers[0].buf : NULL;
}
static bool spi_context_tx_buf_on(const struct spi_context *ctx) { return ctx->tx_buf != NULL && !bus.complete; }
static bool spi_context_rx_buf_on(const struct spi_context *ctx) { return ctx->rx_buf != NULL && !bus.complete; }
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
    ctx->status = status;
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
        return ctx->status;
    }
    ++bus.extra_wait;
    return -ETIMEDOUT;
}
static void spi_context_clear_completion(struct spi_context *ctx) { ctx->signalled = 0; }
static void spi_context_unlock_bus(struct spi_context *ctx)
{
    const bool attempt = bus.try_at_unlock;
    bus.try_at_unlock = false;
    bus.active_at_unlock = bus.nss;
    ctx->owned = false;
    ctx->owner = NULL;
    if (attempt)
        bus.competition = driver_api_transceive(bus.dev, &unselected, &competitor_tx, NULL);
}
static void spi_context_release(struct spi_context *ctx, int error)
{
    if (!(ctx->config->operation & SPI_LOCK_ON))
        spi_context_unlock_bus(ctx);
}
static void spi_context_unlock_unconditionally(struct spi_context *ctx)
{
    spi_context_unlock_bus(ctx);
}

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

static int gpio_pin_set_dt(const struct gpio_dt_spec *gpio, int level)
{
    if (!level && bus.fail_deassert)
        return -EIO;
    if (level && bus.fail_assert)
        return -EIO;
    bus.nss = level != 0;
    if (level && bus.try_during_select) {
        bus.try_during_select = false;
        bus.competition = driver_api_transceive(bus.dev, &unselected, &competitor_tx, NULL);
    }
    return 0;
}
static void nrfy_spim_enable(NRF_SPIM_Type *registers) { bus.enabled = true; }
static void nrfy_spim_disable(NRF_SPIM_Type *registers) { bus.enabled = false; }
static void k_busy_wait(unsigned us) { bus.pulse_us += us; }
static void spi_nrfx_spim_common_transfer_start(const struct device *dev,
                                                const uint8_t *tx, size_t tx_len,
                                                uint8_t *rx, size_t rx_len)
{
    if (bus.nss && tx == competitor_command)
        bus.unsafely_started = true;
    bus.running = true;
    if (tx && tx_len >= 2) {
        bus.last_write[0] = tx[0];
        bus.last_write[1] = tx[1];
    }
    if (rx && rx_len)
        rx[0] = 6;
    ++bus.starts;
}
static void nrfx_spim_abort(nrfx_spim_t *spim)
{
    bus.running = false;
    bus.pending_end = bus.late_callback;
    bus.late_dispatch = bus.masked && bus.late_callback;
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
    if (bus.pending_end || bus.late_dispatch) {
        bus.late_dispatch = false;
        bus.pending_end = false;
        spim_evt_handler(bus.dev, 1);
    }
}

static int spi_write(const struct device *dev, const struct spi_config *cfg,
                     const struct spi_buf_set *tx)
{
    return driver_api_transceive(dev, cfg, tx, NULL);
}
static int spi_read(const struct device *dev, const struct spi_config *cfg,
                    const struct spi_buf_set *rx)
{
    return driver_api_transceive(dev, cfg, NULL, rx);
}
static lr11xx_hal_status_t wait_on_busy(struct lr11xx_hal_context *ctx)
{
    return LR11XX_HAL_STATUS_OK;
}
static void zp_hw_io_error(int error, bool busy) { bus.last_error = error; }
static void zp_hw_refuse_tx(void) { ++bus.refusals; }
static bool zp_hw_cad_command_allowed(void *dev) { return false; }
static bool zp_hw_mark_trigger(void *dev) { return false; }
static void zp_hw_mark_command_done(void *dev) {}

#ifdef DISPLAY_CASE
struct mipi_dbi_config { struct spi_config config; };
struct mipi_dbi_spi_config { const struct device *spi_dev; };
struct ssd16xx_config {
    const struct device *mipi_dev;
    struct mipi_dbi_config dbi_config;
    struct gpio_dt_spec busy_gpio;
};
struct ssd16xx_data { bool read_supported; };
struct mipi_dbi_driver_api {
    int (*release)(const struct device *, const struct mipi_dbi_config *);
};
static int driver_api_release(const struct device *dev, const struct spi_config *cfg);
static int mipi_dbi_spi_release(const struct device *dev, const struct mipi_dbi_config *cfg);
static const struct mipi_dbi_driver_api mipi_dbi_api = {.release = mipi_dbi_spi_release};
#define SPI_DRIVER_API_spi (&spi_api)
#define SPI_DRIVER_API_mipi_dbi (&mipi_dbi_api)
#undef DEVICE_API_GET
#define DEVICE_API_GET(class, dev) SPI_DRIVER_API_##class

static int spi_release(const struct device *dev, const struct spi_config *cfg)
{
    return driver_api_release(dev, cfg);
}
#define SSD16XX_BUSY_DELAY 1
#define __ASSERT(condition, ...) do { if (!(condition)) abort(); } while (0)
static int busy_level;
static unsigned busy_high_reads, busy_sleeps, panel_reads;

static int gpio_pin_get_dt(const struct gpio_dt_spec *gpio)
{
    if (busy_high_reads != 0) {
        --busy_high_reads;
        return 1;
    }
    return busy_level;
}

static void k_msleep(unsigned ms) { ++busy_sleeps; }
static int mipi_dbi_command_read(const struct device *dev, const struct mipi_dbi_config *cfg,
                                const uint8_t *cmd, size_t cmd_len, uint8_t *data, size_t len)
{
    ++panel_reads;
    memset(data, 0, len);
    return 0;
}
static int mipi_dbi_command_write(const struct device *dev, const struct mipi_dbi_config *cfg,
                                 uint8_t cmd, const uint8_t *bytes, size_t len)
{
    const struct mipi_dbi_spi_config *mipi = dev->config;
    uint8_t command[] = {cmd, len == 0 ? 0 : bytes[0]};
    const struct spi_buf buffer = {.buf = command, .len = sizeof(command)};
    const struct spi_buf_set tx = {.buffers = &buffer, .count = 1};

    return driver_api_transceive(mipi->spi_dev, &cfg->config, &tx, NULL);
}
#define ZEPHCORE_DISPLAY_HAS_SSD16XX 1
#define CONFIG_ZEPHCORE_DISPLAY_EPD_FULL_REFRESH_INTERVAL 16
static const struct device *disp_dev;
static bool disp_initialized, is_epd, disp_on;
static uint32_t epd_frame_hash, epd_last_frame_hash, epd_partial_count;
#ifdef DISPLAY_CACHE_VALIDITY
static bool epd_frame_cache_valid, epd_full_refresh_required;
#endif
enum refresh_step { BLANK = 1, WHITE, UNBLANK, DRAW, REFRESH_STEPS };
static unsigned display_calls[REFRESH_STEPS];
static enum refresh_step fail_refresh_step;

static int panel_step(enum refresh_step step)
{
    ++display_calls[step];
    return fail_refresh_step == step ? -EIO : 0;
}

static bool doom_game_is_running(void) { return false; }
static void epd_sleep(void) {}
static void color_flush_ops(void) {}
static int display_blanking_off(const struct device *dev) { return panel_step(UNBLANK); }
static int display_blanking_on(const struct device *dev) { return panel_step(BLANK); }
static int ssd16xx_fill_ram_white(const struct device *dev) { return panel_step(WHITE); }
static inline int ssd16xx_write_cmd(const struct device *dev, uint8_t cmd,
                             const uint8_t *bytes, size_t len);
static int cfb_framebuffer_finalize(const struct device *dev)
{
    const uint8_t data = 0xff;
    int ret = panel_step(DRAW);
    return ret < 0 ? ret : ssd16xx_write_cmd(dev, 0x24, &data, 1);
}
#endif

/* DRIVER SOURCE */

static int test_spim(void)
{
    struct driver_data data = {0};
    const struct device dev = {.data = &data};
    const uint8_t write_bytes[] = {0x1d, 0};
    const uint8_t standby_bytes[] = {0x80, 0x00};
    const struct spi_buf write_buf = {(void *)write_bytes, 2};
    const struct spi_buf standby_buf = {(void *)standby_bytes, 2};
    const struct spi_buf_set write = {&write_buf, 1}, standby = {&standby_buf, 1};
    struct spi_config normal = {.cs = {true, {&dev, 1}}};
    struct spi_config held = {.operation = SPI_HOLD_ON_CS | SPI_LOCK_ON,
                              .cs = {true, {&dev, 1}}};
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

#ifdef NSS_CASE
static const uint8_t lr_standby[] = {0x01, 0x1c};
static const uint8_t sx_standby[] = {0x80, 0x00};
static const uint8_t write_command[] = {0x01, 0x13};

static int chip_write(struct lr11xx_hal_context *hal, const struct spi_config *cfg,
                      bool manual, const uint8_t *bytes)
{
    if (manual)
        return lr11xx_hal_write(hal, bytes, 2, NULL, 0) == LR11XX_HAL_STATUS_OK
            ? 0 : bus.last_error;

    const struct spi_buf buf = {(void *)bytes, 2};
    const struct spi_buf_set tx = {&buf, 1};
    return driver_api_transceive(hal->spi_dev, cfg, &tx, NULL);
}

static int test_nss(void)
{
    for (unsigned mode = 0; mode < 2; ++mode) {
        const bool manual = mode == 0;
        struct driver_data data = {0};
        const struct device dev = {.data = &data};
        const struct spi_config cfg = {.cs = {true, {&dev, 1}}};
        struct lr11xx_hal_context hal = {.spi_dev = &dev, .nss = {&dev, 2}};
        const uint8_t *standby = manual ? lr_standby : sx_standby;

        for (unsigned scenario = 0; scenario < 3; ++scenario) {
            bus = (__typeof__(bus)){.dev = &dev};
            bus.wait_mode = scenario == 2 ? 1 : 0;
            bus.late_callback = scenario == 1;
            bus.try_during_select = true;
            CHECK(chip_write(&hal, &cfg, manual, write_command) == -ETIMEDOUT);
            CHECK(!bus.active_at_unlock); /* ec07e21 releases the bus while HAL-NSS is active. */
            CHECK(bus.competition == -EBUSY && !bus.unsafely_started);
            CHECK(!bus.nss && !bus.enabled && !bus.running && !bus.pending_end &&
                  !data.ctx.owned);
            CHECK(data.ctx.signalled == 0 && bus.pm == 0);
            CHECK(bus.starts == 1 && bus.aborts == (scenario < 2));

            bus.wait_mode = 2;
            CHECK(chip_write(&hal, &cfg, manual, standby) == 0);
            CHECK(bus.starts == 2 && bus.last_write[0] == standby[0] &&
                  bus.last_write[1] == standby[1]);
            CHECK(!bus.nss && !data.ctx.owned && !data.ctx.signalled);
        }

        for (unsigned timeout = 0; timeout < 2; ++timeout) {
            bus = (__typeof__(bus)){.dev = &dev, .wait_mode = timeout ? 0 : 2};
            bus.fail_deassert = true;
            bus.try_at_unlock = true;
            CHECK(chip_write(&hal, &cfg, manual, write_command) ==
                  (timeout ? -ETIMEDOUT : -EIO));
            CHECK(bus.nss && !bus.enabled && !bus.running && bus.competition == -EIO);
            CHECK(bus.starts == 1 && !bus.unsafely_started && bus.pm == 0);
            CHECK(chip_write(&hal, &cfg, manual, standby) == -EIO);
            CHECK(bus.starts == 1);

            bus.fail_deassert = false;
            bus.wait_mode = 2;
            CHECK(chip_write(&hal, &cfg, manual, standby) == 0);
            CHECK(bus.starts == 2 && bus.last_write[0] == standby[0] &&
                  bus.last_write[1] == standby[1]);
            CHECK(!bus.nss && !bus.running && !data.ctx.owned && !data.ctx.signalled);

            bus.fail_assert = true;
            CHECK(chip_write(&hal, &cfg, manual, write_command) == -EIO);
            CHECK(bus.starts == 2 && !bus.nss && !data.ctx.owned);
        }

        if (manual) {
            bus = (__typeof__(bus)){.dev = &dev, .wait_mode = 2};
            hal.radio_is_sleeping = true;
            bus.try_during_select = true;
            CHECK(check_device_ready(&hal) == LR11XX_HAL_STATUS_OK);
            CHECK(bus.pulse_us == 10 && bus.competition == -EBUSY);
            CHECK(bus.starts == 0 && !bus.nss && !data.ctx.owned);

            const uint8_t blocked[] = {0x0a, 0x0c, 0x19, 0x1a, 0x31};
            for (size_t i = 0; i < sizeof(blocked); ++i) {
                const uint8_t tx[] = {0x02, blocked[i]};
                CHECK(lr11xx_hal_write(&hal, tx, sizeof(tx), NULL, 0) ==
                      LR11XX_HAL_STATUS_ERROR);
            }
            const uint8_t coupled_cad[] = {0x02, 0x0d, 2, 73, 10, 0x10, 0, 0, 0};
            CHECK(lr11xx_hal_write(&hal, coupled_cad, sizeof(coupled_cad), NULL, 0) ==
                  LR11XX_HAL_STATUS_ERROR);
            CHECK(bus.refusals == sizeof(blocked) + 1 && bus.starts == 0);

            uint8_t bytes[2] = {0};
            const uint8_t read[] = {0x02, 0x03};
            CHECK(lr11xx_hal_read(&hal, read, 2, bytes, sizeof(bytes)) == LR11XX_HAL_STATUS_OK);
            CHECK(bus.starts == 2 && !bus.nss && !data.ctx.owned);
            CHECK(lr11xx_hal_direct_read(&hal, bytes, sizeof(bytes)) == LR11XX_HAL_STATUS_OK);
            CHECK(bus.starts == 3 && !bus.nss && !data.ctx.owned);
            CHECK(lr11xx_hal_abort_blocking_cmd(&hal) == LR11XX_HAL_STATUS_OK);
            CHECK(bus.starts == 4 && !bus.nss && !data.ctx.owned);
        }
    }

    struct driver_data data = {0};
    const struct device dev = {.data = &data};
    bus = (__typeof__(bus)){.dev = &dev, .wait_mode = 2};
    const struct spi_config hold_only = {
        .operation = SPI_HOLD_ON_CS, .cs = {true, {&dev, 1}},
    };
    const struct spi_config hold_locked = {
        .operation = SPI_HOLD_ON_CS | SPI_LOCK_ON, .cs = {true, {&dev, 1}},
    };
    const struct spi_buf own_buf = {(void *)write_command, 2};
    const struct spi_buf_set own_tx = {&own_buf, 1};
    CHECK(driver_api_transceive(&dev, &hold_only, &own_tx, NULL) == 0);
    CHECK(!bus.nss && !data.ctx.owned);
    CHECK(driver_api_transceive(&dev, &hold_locked, &own_tx, NULL) == 0);
    CHECK(bus.nss && data.ctx.owned);
    CHECK(driver_api_transceive(&dev, &unselected, &competitor_tx, NULL) == -EBUSY);
    CHECK(driver_api_release(&dev, &hold_locked) == 0);
    CHECK(!bus.nss && !data.ctx.owned);
    puts("SPIM driver and LR1110 HAL NSS, exclusive recovery and SetStandby passed");
    return EXIT_SUCCESS;
}
#endif

#ifdef DISPLAY_CASE
static int test_display(void)
{
    struct driver_data spi3_data = {0}, spi2_data = {0};
    const struct device spi3 = {.data = &spi3_data}, spi2 = {.data = &spi2_data};
    const struct mipi_dbi_spi_config mipi_config = {.spi_dev = &spi3};
    const struct device mipi = {.config = &mipi_config};
    const struct ssd16xx_config panel_config = {
        .mipi_dev = &mipi,
        .dbi_config.config = {.operation = SPI_HOLD_ON_CS | SPI_LOCK_ON,
                              .cs = {true, {&spi3, 1}}},
    };
    struct ssd16xx_data panel_data = {.read_supported = true};
    const struct device display = {.config = &panel_config, .data = &panel_data};
    const uint8_t payload = 0xff;

    bus = (__typeof__(bus)){.dev = &spi3, .wait_mode = 2, .fail_deassert = true};
    CHECK(ssd16xx_write_cmd(&display, 0x24, &payload, 1) == -EIO);
    CHECK(bus.nss && !bus.running && !spi3_data.ctx.owned && bus.starts == 1);
    CHECK(ssd16xx_write_cmd(&display, 0x24, &payload, 1) == -EIO);
    CHECK(bus.starts == 1); /* Deassert retries, transfer remains blocked. */

    const __typeof__(bus) spi3_bus = bus;
    bus = (__typeof__(bus)){.dev = &spi2, .wait_mode = 2};
    const uint8_t standby[] = {0x80, 0};
    const struct spi_buf cmd = {.buf = (void *)standby, .len = sizeof(standby)};
    const struct spi_buf_set tx = {.buffers = &cmd, .count = 1};
    CHECK(driver_api_transceive(&spi2, &unselected, &tx, NULL) == 0);
    CHECK(bus.starts == 1 && bus.last_write[0] == 0x80);

    bus = spi3_bus;
    bus.fail_deassert = false;
    CHECK(ssd16xx_write_cmd(&display, 0x24, &payload, 1) == 0);
    CHECK(bus.starts == 2 && !bus.nss && !spi3_data.ctx.owned);
    bus.wait_mode = 0;
    CHECK(ssd16xx_write_cmd(&display, 0x24, &payload, 1) == -ETIMEDOUT);
    disp_dev = &display;
    disp_initialized = is_epd = disp_on = true;
    bus.wait_mode = 2;
#if BUSY_CASE
    {
        const unsigned starts = bus.starts;
        uint8_t readback;
        busy_level = -EIO;
        CHECK(ssd16xx_write_cmd(&display, 0x24, &payload, 1) == -EIO);
        CHECK(bus.starts == starts && !bus.nss && !spi3_data.ctx.owned);
        busy_level = -ETIMEDOUT;
        busy_high_reads = 1;
        CHECK(ssd16xx_read_cmd(&display, 0x24, &readback, 1) == -ETIMEDOUT);
        CHECK(busy_sleeps == 1 && panel_reads == 0);
        busy_level = 0;
        busy_high_reads = 1;
        CHECK(ssd16xx_read_cmd(&display, 0x24, &readback, 1) == 0);
        CHECK(busy_sleeps == 2 && panel_reads == 1);

        epd_frame_hash = 42;
        mc_display_finalize();
        CHECK(epd_frame_cache_valid && epd_last_frame_hash == 42);
        epd_partial_count = CONFIG_ZEPHCORE_DISPLAY_EPD_FULL_REFRESH_INTERVAL - 1;
        epd_frame_hash = 77;
        busy_level = -EIO;
        busy_high_reads = 1;
        mc_display_finalize();
        CHECK(!epd_frame_cache_valid && epd_full_refresh_required);
        CHECK(epd_last_frame_hash == 42 && bus.starts == starts + 1);

        const unsigned blanks = display_calls[BLANK];
        busy_level = 0;
        epd_frame_hash = 42;
        mc_display_finalize();
        CHECK(epd_frame_cache_valid && !epd_full_refresh_required && epd_last_frame_hash == 42);
        CHECK(display_calls[BLANK] == blanks + 1 && bus.starts == starts + 2 && !bus.nss);
        mc_display_finalize();
        CHECK(bus.starts == starts + 2);
        puts("SSD16xx propagates BUSY read errors and refreshes the invalidated cache");
        return EXIT_SUCCESS;
    }
#endif
    if (CACHE_CASE) {
        epd_frame_hash = 42;
        mc_display_finalize();
        CHECK(epd_last_frame_hash == 42);
        for (enum refresh_step step = BLANK; step < REFRESH_STEPS; ++step) {
            epd_partial_count = CONFIG_ZEPHCORE_DISPLAY_EPD_FULL_REFRESH_INTERVAL - 1;
            epd_frame_hash = 77;
            fail_refresh_step = step;
            mc_display_finalize();
            CHECK(epd_last_frame_hash == 42);

            const unsigned draws = display_calls[DRAW];
            const unsigned blanks = display_calls[BLANK];
            const unsigned fills = display_calls[WHITE];
            const unsigned unblanks = display_calls[UNBLANK];
            const unsigned starts = bus.starts;
            epd_frame_hash = 42; /* Re-request the image cached before failure. */
            fail_refresh_step = 0;
            mc_display_finalize();
            CHECK(display_calls[DRAW] == draws + 1);
            CHECK(display_calls[BLANK] == blanks + 1 && display_calls[WHITE] == fills + 1);
            CHECK(display_calls[UNBLANK] == unblanks + 1 && bus.starts == starts + 1);
            CHECK(epd_last_frame_hash == 42 && epd_partial_count == 0);
            mc_display_finalize();
            CHECK(bus.starts == starts + 1 && display_calls[DRAW] == draws + 1);
        }
        puts("M1 restores the old image after failure at every full-refresh step");
        return EXIT_SUCCESS;
    }
    for (unsigned periodic = 0; periodic < 2; ++periodic) {
        epd_partial_count = periodic ? CONFIG_ZEPHCORE_DISPLAY_EPD_FULL_REFRESH_INTERVAL : 0;
        ++epd_frame_hash;
        bus.fail_deassert = true;
        mc_display_finalize();
        CHECK(epd_last_frame_hash != epd_frame_hash);
        bus.fail_deassert = false;
        mc_display_finalize();
        CHECK(epd_last_frame_hash == epd_frame_hash && !bus.nss);
    }
    puts("SSD16xx release failure, SPI3 recovery, and independent SPI2 passed");
    return EXIT_SUCCESS;
}
#endif

int main(void)
{
#if defined(DISPLAY_CASE)
    return test_display();
#elif defined(NSS_CASE)
    return test_nss();
#else
    return test_spim();
#endif
}
