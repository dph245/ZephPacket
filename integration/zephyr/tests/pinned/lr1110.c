/* SPDX-License-Identifier: MIT */
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define K_FOREVER 0
#define ARG_UNUSED(x) (void)(x)
#define LOG_WRN(...) ((void)0)
#define LOG_INF(...) ((void)0)
#define LOG_DBG(...) ((void)0)
#define LOG_ERR(...) ((void)0)
#define CLAMP(x, lo, hi) ((x) < (lo) ? (lo) : (x) > (hi) ? (hi) : (x))
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define GPIO_INT_DISABLE 0
#define GPIO_INT_EDGE_RISING 1
#define GPIO_INT_EDGE_TO_ACTIVE 1
#define LR11XX_SYSTEM_IRQ_ALL_MASK 0x0bffcffcU
#define LR11XX_SYSTEM_IRQ_CMD_ERROR (1U << 22)
#define LR11XX_SYSTEM_IRQ_ERROR (1U << 23)
#define LR11XX_SYSTEM_STANDBY_CFG_RC 0
#define LR11XX_SYSTEM_CMD_STATUS_OK 2
#define LR11XX_SYSTEM_CMD_STATUS_DATA 3
#define LR11XX_SYSTEM_CHIP_MODE_RX 4
#define LR11XX_STATUS_OK 0
#define LR11XX_STATUS_ERROR 1
#define LR11XX_HAL_STATUS_OK 0
#define LR11XX_HAL_STATUS_ERROR 1
#define LR11XX_RADIO_RX_DUTY_CYCLE_MODE_RX 0
enum lora_radio_op { LORA_RADIO_OP_NONE, LORA_RADIO_OP_RX, LORA_RADIO_OP_RX_DUTY_CYCLE, LORA_RADIO_OP_CONFIG };
struct gpio_dt_spec { int unused; };

struct lr11xx_config {
    int pa_duty_cycle, pa_hp_sel, tcxo_voltage_mv;
    unsigned rfswitch_enable, rfswitch_standby, rfswitch_rx;
    unsigned rfswitch_tx, rfswitch_tx_hp, rfswitch_gnss;
    bool rx_boosted;
};
struct spi_config { int unused; };
struct spi_buf { void *buf; size_t len; };
struct spi_buf_set { const struct spi_buf *buffers; size_t count; };
struct lr11xx_hal_context {
    struct gpio_dt_spec dio1, nss;
    const struct device *spi_dev;
    struct spi_config spi_cfg;
    bool radio_is_sleeping;
};
typedef int lr11xx_hal_status_t;
typedef uint32_t lr11xx_system_irq_mask_t;
typedef int lr11xx_system_standby_cfg_t;
struct lora_modem_config {
    unsigned frequency, datarate, bandwidth, coding_rate, preamble_len, tx_power;
    bool packet_crc_disable, iq_inverted, public_network;
};

struct device;
struct zp_hw_cad_ops {
    int (*standby)(const struct device *);
    int (*disarm)(const struct device *);
    int (*verify_standby)(const struct device *);
    int (*fence)(const struct device *);
    int (*config_recover)(const struct device *);
};
struct lora_radio_zc_ops { struct zp_hw_cad_ops candidate_cad; };
struct lora_radio_zc {
    const struct lora_radio_zc_ops *ops;
    bool candidate_locked, rx_packet_active;
};
struct lora_radio_data { bool configured, irq_stale; int lock; enum lora_radio_op op; };
typedef int (*lora_radio_config_fn)(const struct device *, const void *);
#define LORA_RADIO_ZC(dev) (&((struct lr11xx_data *)(dev)->data)->zc)

struct lr11xx_data {
    struct lora_radio_data common;
    struct lora_radio_zc zc;
    struct lr11xx_hal_context hal_ctx;
    struct lora_modem_config modem_cfg;
    bool in_standby, dio1_routed, rx_boost_enabled, rx_boost_applied;
    bool candidate_reset_pending, drive_dio_in_sleep, hw_initialized;
    uint8_t last_reset_status;
    int8_t last_snr_x4;
    unsigned dio1_stuck_count;
    uint32_t last_irq_raw;
    bool rx_buffer_needs_correction;
};
struct device { void *data; const void *config; };
typedef int lr11xx_status_t;
typedef struct { int command_status; } lr11xx_system_stat1_t;
typedef struct { int chip_mode; } lr11xx_system_stat2_t;

static struct {
    bool armed, pending, receiving, fail_clear, fail_enable, high_on_enable;
    unsigned commands, delivered;
    bool route, fail_route, fail_standby, force_reentry;
    unsigned route_writes, standby_commands, calibrations;
    unsigned reject_opcode, reject_status, command_status, reset_status;
    unsigned status_reads, reset_clears, failed_get_status, board_settings;
    bool waiting_for_busy, hw_reset_allowed;
    unsigned observed_reset, irq_losses, irq_notes, clear_writes, fail_irq_read;
    uint32_t irq, irq_on_clear, last_clear, cleared_irq, irq_clear_stuck;
    uint32_t last_reported, last_rx_steps;
    unsigned op_writes[256];
    bool fail_busy, cad_gate;
    unsigned cad_handoffs, cad_returns, status_reads_at_return;
    unsigned buffer_reads, buffer_clears, standby_at_read, standby_at_clear;
    bool fail_buffer_clear;

} radio;

#define CHECK(test) do { if (!(test)) { fprintf(stderr, "%s:%d: %s\n", \
    __FILE__, __LINE__, #test); return EXIT_FAILURE; } } while (0)

static int gpio_pin_interrupt_configure_dt(const struct gpio_dt_spec *gpio, int mode)
{
    if (mode && radio.fail_enable)
        return -EIO;
    radio.armed = mode != GPIO_INT_DISABLE;
    if (radio.armed && radio.high_on_enable)
        radio.pending = true;
    return 0;
}
static int gpio_pin_get_dt(const struct gpio_dt_spec *gpio) { return radio.pending; }
static uint32_t sys_get_be32(const uint8_t *bytes)
{
    return ((uint32_t)bytes[0] << 24) | ((uint32_t)bytes[1] << 16) |
        ((uint32_t)bytes[2] << 8) | bytes[3];
}

#ifndef CHIP_CASE
static int lr11xx_system_clear_irq_status(void *ctx, uint32_t mask)
{
    if (radio.fail_clear)
        return LR11XX_STATUS_ERROR;
    radio.pending = false;
    return 0;
}
static int lr11xx_system_set_standby(void *ctx, int mode)
{
    ++radio.standby_commands;
    if (radio.fail_standby)
        return LR11XX_STATUS_ERROR;
    radio.receiving = false;
    return 0;
}
static int lr11xx_hal_direct_read(const void *ctx, uint8_t *bytes, uint16_t length)
{
    bytes[0] = 4;
    bytes[1] = radio.receiving ? 9 : 3;
    memset(bytes + 2, 0, length - 2);
    return 0;
}
static int lr11xx_system_clear_reset_status_info(void *ctx) { return 0; }
#else
enum {
    LR11XX_SYSTEM_GET_STATUS_OC = 0x0100,
    LR11XX_SYSTEM_SET_STANDBY_OC = 0x011c,
    LR11XX_SYSTEM_SET_STANDBY_CMD_LENGTH = 3,
    LR11XX_SYSTEM_SET_DIO_IRQ_PARAMS_CMD_LENGTH = 10,
    LR11XX_SYSTEM_SET_DIOIRQPARAMS_OC = 0x0113,
    LR11XX_SYSTEM_CLEAR_IRQ_CMD_LENGTH = 6,
    LR11XX_SYSTEM_CLEAR_IRQ_OC = 0x0114,
};

static int chip_transfer(const struct spi_buf_set *tx, const struct spi_buf_set *rx)
{
    unsigned opcode = 0;
    if (tx && tx->buffers[0].len >= 2) {
        const uint8_t *bytes = tx->buffers[0].buf;
        opcode = ((unsigned)bytes[0] << 8) | bytes[1];
    }
    if (rx) {
        const struct spi_buf *buf = rx->buffers;
        uint8_t *bytes = buf->buf;
        if (opcode != 0 || radio.waiting_for_busy)
            abort();
        if (buf->len == 6 && radio.fail_irq_read != 0) {
            --radio.fail_irq_read;
            return -EIO;
        }
        memset(bytes, 0, buf->len);
        bytes[0] = (uint8_t)(radio.command_status << 1);
        bytes[1] = (uint8_t)((radio.reset_status << 4) | (radio.receiving ? 9 : 3));
        ++radio.status_reads;
        if (buf->len == 6) {
            const uint32_t irq = radio.irq;
            bytes[2] = irq >> 24;
            bytes[3] = irq >> 16;
            bytes[4] = irq >> 8;
            bytes[5] = irq;
        }
        return 0;
    }
    /* Every write reaches the chip over successful SPI and BUSY completion.
     * Command-phase bytes describe the previous command and are ignored here. */
    radio.waiting_for_busy = true;
    radio.command_status = 2;
    ++radio.op_writes[opcode & 0xff];
    if (opcode == radio.reject_opcode) {
        radio.command_status = radio.reject_status;
        return 0;
    }
    switch (opcode) {
    case LR11XX_SYSTEM_SET_DIOIRQPARAMS_OC:
        radio.route = true;
        break;
    case LR11XX_SYSTEM_CLEAR_IRQ_OC:
        ++radio.clear_writes;
        radio.last_clear = sys_get_be32((const uint8_t *)tx->buffers[0].buf + 2);
        radio.cleared_irq |= radio.last_clear;
        if (radio.irq_on_clear) {
            radio.irq |= radio.irq_on_clear;
            radio.irq_on_clear = 0;
            radio.receiving = false;
        }
        radio.irq = (radio.irq & ~radio.last_clear) | radio.irq_clear_stuck;
        radio.pending = radio.irq != 0;
        break;
    case LR11XX_SYSTEM_SET_STANDBY_OC:
        radio.receiving = false;
        break;
    case LR11XX_SYSTEM_GET_STATUS_OC:
        if (tx->buffers[0].len != 6)
            abort();
        if (radio.failed_get_status) {
            --radio.failed_get_status;
            radio.command_status = 1;
        } else {
            ++radio.reset_clears;
            radio.reset_status = 0;
        }
        break;
    }
    return 0;
}
static int zp_nrfx_spim_manual_nss(const struct device *dev, const struct spi_config *cfg,
                                 const struct gpio_dt_spec *gpio, const struct spi_buf_set *tx,
                                 const struct spi_buf_set *rx)
{
    return chip_transfer(tx, rx);
}
static int spi_write(const struct device *dev, const struct spi_config *cfg,
                     const struct spi_buf_set *tx) { return chip_transfer(tx, NULL); }
static int spi_read(const struct device *dev, const struct spi_config *cfg,
                    const struct spi_buf_set *rx) { return chip_transfer(NULL, rx); }
static int check_device_ready(struct lr11xx_hal_context *ctx) { return LR11XX_HAL_STATUS_OK; }
static int wait_on_busy(struct lr11xx_hal_context *ctx)
{
    radio.waiting_for_busy = false;
    return radio.fail_busy ? LR11XX_HAL_STATUS_ERROR : LR11XX_HAL_STATUS_OK;
}
static void k_busy_wait(unsigned us) {}
static void zp_hw_io_error(int cause, bool busy) {}
static void zp_hw_refuse_tx(void) {}
static bool zp_hw_mark_trigger(const struct device *dev)
{
    ++radio.cad_handoffs;
    return radio.cad_gate;
}
static bool zp_hw_cad_command_allowed(const struct device *dev) { return radio.cad_gate; }
static void zp_hw_mark_command_done(const struct device *dev)
{
    ++radio.cad_returns;
    radio.status_reads_at_return = radio.status_reads;
}
#endif
static int lr11xx_hal_direct_read(const void *ctx, uint8_t *bytes, uint16_t length);
static lr11xx_hal_status_t lr11xx_hal_write(const void *ctx, const uint8_t *command, uint16_t length,
                            const uint8_t *data, uint16_t data_length);
static int lr11xx_system_get_status(void *ctx, lr11xx_system_stat1_t *s1,
                                    lr11xx_system_stat2_t *s2, void *unused)
{
    if (s1)
        s1->command_status = LR11XX_SYSTEM_CMD_STATUS_OK;
    if (s2) {
        s2->chip_mode = radio.force_reentry ? 2 : LR11XX_SYSTEM_CHIP_MODE_RX;
        radio.force_reentry = false;
    }
    return 0;
}

static int lr11xx_system_get_irq_status(void *ctx, uint32_t *irq)
{
    uint8_t status[6];
    int ret = lr11xx_hal_direct_read(ctx, status, sizeof(status));
    if (ret == 0)
        *irq = sys_get_be32(status + 2);
    return ret;
}
static void lora_radio_zc_irq_note(const struct device *dev, uint32_t irq)
{
    ++radio.irq_notes;
    radio.last_reported = irq;
}
static void zp_hw_lr1110_irq_lost(int cause) { ++radio.irq_losses; }

static int test_write(void *ctx, uint16_t opcode)
{
#ifdef CHIP_CASE
    const uint8_t bytes[] = {opcode >> 8, opcode};
    return lr11xx_hal_write(ctx, bytes, sizeof(bytes), NULL, 0);
#else
    return LR11XX_STATUS_OK;
#endif
}

typedef int lr11xx_radio_lora_sf_t;
typedef struct { int sf, bw, cr, ldro; } lr11xx_radio_mod_params_lora_t;
typedef struct { int preamble_len_in_symb, header_type, pld_len_in_bytes, crc, iq; } lr11xx_radio_pkt_params_lora_t;
typedef struct { int pa_sel, pa_reg_supply, pa_duty_cycle, pa_hp_sel; } lr11xx_radio_pa_cfg_t;
enum {LR11XX_RADIO_LORA_PKT_EXPLICIT, LR11XX_RADIO_LORA_CRC_OFF,
      LR11XX_RADIO_LORA_CRC_ON, LR11XX_RADIO_LORA_IQ_INVERTED,
      LR11XX_RADIO_LORA_IQ_STANDARD, LR11XX_RADIO_PA_SEL_HP,
      LR11XX_RADIO_PA_REG_SUPPLY_VBAT, LR11XX_RADIO_RAMP_48_US};
enum { LR11XX_SYSTEM_IRQ_RX_DONE = 1 << 3, LR11XX_SYSTEM_IRQ_TX_DONE = 1 << 2,
       LR11XX_SYSTEM_IRQ_TIMEOUT = 1 << 10, LR11XX_SYSTEM_IRQ_CRC_ERROR = 1 << 7,
       LR11XX_SYSTEM_IRQ_HEADER_ERROR = 1 << 6, LR11XX_SYSTEM_IRQ_SYNC_WORD_HEADER_VALID = 1 << 5,
       LR11XX_SYSTEM_IRQ_CAD_DONE = 1 << 8, LR11XX_SYSTEM_IRQ_CAD_DETECTED = 1 << 9 };
#if IRQ_CASE == 6
typedef struct { uint8_t pld_len_in_bytes, buffer_start_pointer; } lr11xx_radio_rx_buffer_status_t;

static bool lr11xx_rx_header_lacks_crc(struct lr11xx_data *data) { return false; }
static int lr11xx_radio_get_rx_buffer_status(void *ctx, lr11xx_radio_rx_buffer_status_t *status)
{
    *status = (lr11xx_radio_rx_buffer_status_t){.pld_len_in_bytes = 1, .buffer_start_pointer = 4};
    return LR11XX_STATUS_OK;
}
static int lr11xx_hal_read(void *ctx, const uint8_t *cmd, size_t cmd_len,
                           uint8_t *bytes, size_t len)
{
    memset(bytes, 0, len);
    return LR11XX_HAL_STATUS_OK;
}
static int lr11xx_regmem_read_buffer8(void *ctx, uint8_t *buf, uint8_t start, uint8_t len)
{
    if (start != 4 || len != 1)
        abort();
    ++radio.buffer_reads;
    radio.standby_at_read = radio.op_writes[LR11XX_SYSTEM_SET_STANDBY_OC & 0xff];
    buf[0] = 0xa5;
    return LR11XX_STATUS_OK;
}
static int lr11xx_regmem_clear_rxbuffer(void *ctx)
{
    ++radio.buffer_clears;
    radio.standby_at_clear = radio.op_writes[LR11XX_SYSTEM_SET_STANDBY_OC & 0xff];
    return radio.fail_buffer_clear ? LR11XX_STATUS_ERROR : LR11XX_STATUS_OK;
}
#endif

static int bw_enum_to_lr11xx(int value) { return value; }
static int cr_enum_to_lr11xx(int value) { return value; }
static int lr11xx_ldro(const struct lora_modem_config *mc) { return 0; }
static int lr11xx_radio_set_rf_freq(void *ctx, int frequency) { return test_write(ctx, 0x020b); }
static int lr11xx_radio_set_lora_mod_params(void *ctx, const lr11xx_radio_mod_params_lora_t *mp) { return test_write(ctx, 0x020f); }
static int lr11xx_radio_set_lora_pkt_params(void *ctx, const lr11xx_radio_pkt_params_lora_t *pp) { return test_write(ctx, 0x0210); }
static int lr11xx_radio_set_lora_sync_word(void *ctx, int word) { return test_write(ctx, 0x022b); }
static void lr11xx_radio_set_pa_cfg(void *ctx, const lr11xx_radio_pa_cfg_t *pa) {}
static void lr11xx_radio_set_tx_params(void *ctx, int power, int ramp) {}
static int lr11xx_radio_cfg_rx_boosted(void *ctx, bool enabled) { return test_write(ctx, 0x0227); }
#ifndef CHIP_CASE
static int lr11xx_system_set_dio_irq_params(void *ctx, uint32_t first, uint32_t second)
{
    ++radio.route_writes;
    if (radio.fail_route) {
        return LR11XX_STATUS_ERROR;
    }
    radio.route = (first & LR11XX_SYSTEM_IRQ_RX_DONE) != 0;
    return 0;
}

#endif

static void lora_radio_zc_rx_reset(const struct device *dev) {}
static void lora_radio_rx_restart(const struct device *dev) {}
static uint32_t zc_lora_ms_to_steps24(uint32_t ms, uint32_t ticks) { return ms ? 100 : 0; }
static uint32_t lr11xx_cad_rx_timeout_steps(struct lr11xx_data *data) { return 500; }

static int lr11xx_radio_set_rx_with_timeout_in_rtc_step(void *ctx, uint32_t steps)
{
    radio.last_rx_steps = steps;
    ++radio.commands;
    radio.receiving = true;
    if (radio.route && radio.armed && !radio.pending)
        ++radio.delivered; /* Model a first RX IRQ on command entry. */
    radio.pending = true;
    return 0;
}
static int lr11xx_radio_set_rx_duty_cycle_with_timings_in_rtc_step(
    void *ctx, uint32_t rx, uint32_t sleep, int mode)
{
    return lr11xx_radio_set_rx_with_timeout_in_rtc_step(ctx, rx);
}

static int lr11xx_system_calibrate_image_in_mhz(void *ctx, int lo, int hi)
{
    ++radio.calibrations;
    return test_write(ctx, 0x0111);
}
static int lr11xx_system_get_errors(void *ctx, uint16_t *errors)
{
    *errors = 0;
    radio.command_status = 2;
    return 0;
}
#ifdef CHECKED_RECOVERY
typedef struct { unsigned hw, type, fw; } lr11xx_system_version_t;
typedef struct { unsigned enable, standby, rx, tx, tx_hp, tx_hf, gnss, wifi; }
    lr11xx_system_rfswitch_cfg_t;
enum { LR11XX_TYPE_LR1110 = 1, LR11XX_MIN_FW_SYNC_WORD = 0x300,
       LR11XX_MIN_FW_DRIVE_DIO = 0x300, LR11XX_SYSTEM_REG_MODE_DCDC,
       LR11XX_RADIO_FALLBACK_STDBY_RC, LR11XX_RADIO_PKT_TYPE_LORA };
static void k_msleep(int delay) {}
static int lr11xx_hal_reset(void *ctx)
{
    if (!radio.hw_reset_allowed)
        abort(); /* Explicit config recovery must not reset again. */
    radio.reset_status = 2;
    radio.command_status = 2;
    return 0;
}
static int lr11xx_system_get_version(void *ctx, lr11xx_system_version_t *ver)
{
    *ver = (lr11xx_system_version_t){.type = LR11XX_TYPE_LR1110, .fw = 0x400};
    return 0;
}
static int lr11xx_system_clear_errors(void *ctx) { return test_write(ctx, 0x010e); }
static int get_tcxo_voltage(int v) { return v; }
static unsigned lr11xx_tcxo_steps(const struct lr11xx_config *cfg) { return 0; }
static int lr11xx_system_set_tcxo_mode(void *ctx, int v, unsigned ticks) { return test_write(ctx, 0x0117); }
static int lr11xx_system_set_reg_mode(void *ctx, int mode)
{
    ++radio.board_settings;
    return test_write(ctx, 0x0110);
}
static int lr11xx_system_set_dio_as_rf_switch(void *ctx, const lr11xx_system_rfswitch_cfg_t *cfg)
{
    return test_write(ctx, 0x0112);
}
static int lr11xx_system_drive_dio_in_sleep_mode(void *ctx, bool drive)
{
    return test_write(ctx, 0x012a);
}
static void lr11xx_apply_dio_sleep_drive(struct lr11xx_data *data)
{
    lr11xx_system_drive_dio_in_sleep_mode(&data->hal_ctx, true);
}
static int lr11xx_system_calibrate(void *ctx, int mask) { return test_write(ctx, 0x010f); }
static int lr11xx_radio_set_rx_tx_fallback_mode(void *ctx, int mode) { return test_write(ctx, 0x0213); }
static int lr11xx_radio_set_pkt_type(void *ctx, int mode) { return test_write(ctx, 0x020e); }
static void lr11xx_hal_enable_dio1_irq(void *ctx) { abort(); }
#endif

static bool op_is_rx(enum lora_radio_op op)
{
    return op == LORA_RADIO_OP_RX || op == LORA_RADIO_OP_RX_DUTY_CYCLE;
}
static void lora_radio_op_abort(const struct device *dev, int status)
{
    struct lr11xx_data *data = dev->data;
    data->common.op = LORA_RADIO_OP_NONE;
}
static void zp_hw_lr1110_reset_seen(uint8_t reset)
{
    if (reset != radio.reset_status)
        abort();
    radio.observed_reset = reset;
}

static void k_mutex_lock(int *lock, int timeout) {}
static void k_mutex_unlock(int *lock) {}
static int lora_radio_op_begin(const struct device *dev, enum lora_radio_op op)
{
    struct lr11xx_data *data = dev->data;
    if (data->common.op != LORA_RADIO_OP_NONE)
        return -EBUSY;
    data->common.op = op;
    return 0;
}
static void lora_radio_op_end(const struct device *dev, int status)
{
    struct lr11xx_data *data = dev->data;
    data->common.op = LORA_RADIO_OP_NONE;
}
static void zp_diag_note(int event, int op, unsigned id, uint64_t time, int result) {}
static uint64_t zp_zephyr_now_us(void) { return 0; }
enum { ZP_DIAG_LOCKED, ZP_DIAG_RECOVERY, ZP_DIAG_CONFIG };

/* DRIVER SOURCE */

static int test_rearm(void)
{
    struct lr11xx_data data = { .in_standby = true };
    const struct lr11xx_config config = {0};
    const struct device dev = { &data, &config };
    /* The executor tests drive CLEAR, BUSY, ERROR, timeout and recovery
     * through the fence. All hand back the same disabled DIO state. */
    for (unsigned mode = 0; mode < 3; ++mode) {
        radio.armed = false;
        radio.pending = true;
        data.in_standby = true;
        data.zc.candidate_locked = false;
        CHECK(lr11xx_rx_prepare(&dev) == 0);
        const unsigned delivered = radio.delivered;
        const int result = mode == 0 ? lr11xx_rx_start(&dev, 0) :
            mode == 1 ? lr11xx_rx_duty_cycle_start(&dev, 128000, 32000) :
            lr11xx_zc_cad_rx_arm(&dev);
        CHECK(result == 0);
        CHECK(radio.armed);
        CHECK(radio.delivered == delivered + 1);
    }

    for (unsigned fault = 0; fault < 3; ++fault) {
        data.in_standby = true;
        data.zc.candidate_locked = false;
        const unsigned commands = radio.commands;
        radio.fail_clear = fault == 0;
        radio.fail_enable = fault == 1;
        radio.high_on_enable = fault == 2;
        CHECK(lr11xx_rx_start(&dev, 0) < 0);
        CHECK(lr11xx_rx_duty_cycle_start(&dev, 128000, 32000) < 0);
        CHECK(radio.commands == commands);
    }
    puts("LR1110 DIO1 rearm, first RX IRQ, and GPIO/SPI failures passed");
    return EXIT_SUCCESS;
}

#ifdef ROUTING_CASE
static int recovery_standby(const struct device *dev)
{
    return lr11xx_stop(dev, LORA_RADIO_OP_RX);
}

static int test_routing(void)
{
    const struct lr11xx_config config = {0};
    const struct lora_modem_config modem = {.frequency = 869000000};
    const struct lora_radio_zc_ops ops = {
        .candidate_cad = {
            .standby = recovery_standby,
            .disarm = lr11xx_candidate_disarm,
            .verify_standby = lr11xx_candidate_verify_standby,
            .fence = lr11xx_candidate_fence,
        },
    };

    #ifdef CHECKED_IRQ
    const unsigned mode_count = 3;
#else
    const unsigned mode_count = 4;
#endif
    for (unsigned mode = 0; mode < mode_count; ++mode) {
        struct lr11xx_data data = {
            .common.configured = true, .zc.ops = &ops, .in_standby = true,
        };
        const struct device dev = {&data, &config};

        memset(&radio, 0, sizeof(radio));
        if (mode == 3) {
            CHECK(lr11xx_rx_prepare(&dev) == 0);
            radio.force_reentry = true;
        }
        const unsigned writes = radio.route_writes;
        radio.fail_route = true;
        int ret;
        if (mode <= 1) {
            ret = lr11xx_rx_prepare(&dev);
            if (ret == 0) {
                ret = mode == 0 ? lr11xx_rx_start(&dev, 0) :
                    lr11xx_rx_duty_cycle_start(&dev, 128000, 32000);
            }
        } else {
            ret = mode == 2 ? lr11xx_zc_cad_rx_arm(&dev) : lr11xx_rx_start(&dev, 0);
        }

        CHECK(ret == -EIO); /* ec07e21 reports RX success when routing cannot be written. */
        CHECK(radio.route_writes == writes + 1);
        CHECK(radio.commands == (mode == 3 ? 1U : 0U));
        CHECK(!radio.armed && !data.common.configured && data.zc.candidate_locked);

        radio.fail_route = false;
        const unsigned commands = radio.commands;
        CHECK(lr11xx_rx_prepare(&dev) == -EIO);
        CHECK(lr11xx_rx_start(&dev, 0) == -EIO);
        CHECK(lr11xx_rx_duty_cycle_start(&dev, 128000, 32000) == -EIO);
        CHECK(lr11xx_zc_cad_rx_arm(&dev) == -EIO);
        CHECK(radio.commands == commands);

        radio.fail_standby = true;
        CHECK(lora_radio_configure(&dev, lr11xx_apply_config, &modem) == -EIO);
        CHECK(!data.common.configured && data.zc.candidate_locked && !radio.calibrations);
        radio.fail_standby = false;
        radio.fail_route = true;
        CHECK(lora_radio_configure(&dev, lr11xx_apply_config, &modem) == -EIO);
        CHECK(!data.common.configured && data.zc.candidate_locked && radio.calibrations == 1);

        radio.fail_route = false;
        CHECK(lora_radio_configure(&dev, lr11xx_apply_config, &modem) == 0);
        CHECK(data.common.configured && !data.zc.candidate_locked);
        CHECK(radio.route && !radio.armed && !radio.pending && radio.calibrations == 2);
        unsigned delivered = radio.delivered;
        ret = mode == 1 ? lr11xx_rx_duty_cycle_start(&dev, 128000, 32000) :
            mode == 2 ? lr11xx_zc_cad_rx_arm(&dev) : lr11xx_rx_start(&dev, 0);
        CHECK(ret == 0);
        CHECK(radio.armed && radio.delivered == delivered + 1);
    }
    puts("LR1110 DIO1 routing fault, recovery and first RX IRQ passed");
    return EXIT_SUCCESS;
}

#endif

#ifdef CHIP_CASE
static int chip_standby(const struct device *dev)
{
    return lr11xx_stop(dev, LORA_RADIO_OP_RX);
}

static const struct lora_radio_zc_ops chip_ops = {
    .candidate_cad = {
        .standby = chip_standby,
        .disarm = lr11xx_candidate_disarm,
        .verify_standby = lr11xx_candidate_verify_standby,
        .fence = lr11xx_candidate_fence,
#ifdef CHECKED_RECOVERY
        .config_recover = lr11xx_config_recover,
#endif
    },
};
static const struct lr11xx_config chip_cfg;
static const struct lora_modem_config modem_cfg = {.frequency = 869000000};

static int rx_start_mode(const struct device *dev, unsigned mode)
{
    if (mode == 0)
        return lr11xx_rx_start(dev, 0);
    if (mode == 1)
        return lr11xx_rx_duty_cycle_start(dev, 128000, 32000);
    return lr11xx_zc_cad_rx_arm(dev);
}

static int test_commands(void)
{
    const unsigned opcode = CLEAR_CASE ? LR11XX_SYSTEM_CLEAR_IRQ_OC : LR11XX_SYSTEM_SET_DIOIRQPARAMS_OC;
    const unsigned failures[] = {1, 0, 3, 6}; /* PERR, FAIL, DAT, RFU */
    for (unsigned fault = 0; fault < sizeof(failures) / sizeof(failures[0]); ++fault) {
        for (unsigned mode = 0; mode < 3; ++mode) {
            struct lr11xx_data data = {
                .common.configured = true, .zc.ops = &chip_ops, .in_standby = true,
            };
            const struct device dev = {&data, &chip_cfg};
            memset(&radio, 0, sizeof(radio));
            radio.command_status = 2;
            radio.reject_opcode = opcode;
            radio.reject_status = failures[fault];
            /* Clear rejection remains observable even when DIO was already low. */
            data.dio1_routed = radio.route = CLEAR_CASE;
            CHECK(rx_start_mode(&dev, mode) == -EIO);
            CHECK(radio.status_reads > 0 && radio.commands == 0 && !radio.armed);
            CHECK(data.zc.candidate_locked && !data.common.configured);
            radio.reject_opcode = 0xffff;
            CHECK(rx_start_mode(&dev, mode) == -EIO);
            CHECK(lora_radio_configure(&dev, lr11xx_apply_config, &modem_cfg) == 0);
            CHECK(rx_start_mode(&dev, mode) == 0);
        }
    }
    puts("LR1110 command rejection after successful SPI, three RX paths and recovery passed");
    return EXIT_SUCCESS;
}

static int test_reset(void)
{
    struct lr11xx_data data = {.zc.ops = &chip_ops, .zc.candidate_locked = true,
                               .common.irq_stale = true};
    const struct device dev = {&data, &chip_cfg};
    radio.command_status = 2;
    radio.reset_status = 4;
    radio.reject_opcode = LR11XX_SYSTEM_SET_STANDBY_OC;
    radio.reject_status = 1;
    CHECK(lora_radio_configure(&dev, lr11xx_apply_config, &modem_cfg) == -EIO);
    CHECK(data.zc.candidate_locked && radio.reset_status == 4 && !radio.calibrations);

    radio.reject_opcode = 0xffff;
    radio.failed_get_status = 1;
    CHECK(lora_radio_configure(&dev, lr11xx_apply_config, &modem_cfg) == -EIO);
    CHECK(data.zc.candidate_locked && radio.reset_status == 4 && !radio.calibrations);
    CHECK(rx_start_mode(&dev, 0) == -EIO);

    radio.reject_opcode = 0x0110;
    CHECK(lora_radio_configure(&dev, lr11xx_apply_config, &modem_cfg) == -EIO);
    CHECK(radio.reset_clears == 1);
    CHECK(data.last_reset_status == 4 && radio.observed_reset == 4);
    CHECK(data.zc.candidate_locked && !data.common.configured && !radio.calibrations);
    CHECK(radio.reset_status == 0 && radio.board_settings == 1);

    radio.reject_opcode = 0xffff;
    CHECK(lora_radio_configure(&dev, lr11xx_apply_config, &modem_cfg) == 0);
    CHECK(radio.reset_clears == 1 && radio.board_settings == 2 && radio.calibrations == 1);
    CHECK(data.common.configured && !data.zc.candidate_locked && !data.common.irq_stale);
    CHECK(rx_start_mode(&dev, 1) == 0 && radio.delivered == 1);
#if defined(CHECKED_RECOVERY) && !defined(CHECKED_IRQ)
    memset(&radio, 0, sizeof(radio));
    radio.hw_reset_allowed = true;
    radio.reject_opcode = LR11XX_SYSTEM_CLEAR_IRQ_OC;
    radio.reject_status = 1;
    CHECK(lr11xx_hardware_reset(&data, &chip_cfg) == -EIO);
    CHECK(radio.reset_status == 0 && data.candidate_reset_pending);
    CHECK(data.zc.candidate_locked && !data.common.configured);
    radio.hw_reset_allowed = false;
    radio.reject_opcode = 0xffff;
    CHECK(lora_radio_configure(&dev, lr11xx_apply_config, &modem_cfg) == 0);
    CHECK(radio.board_settings == 2 && !data.candidate_reset_pending);
#endif
    puts("LR1110 explicit reset acknowledgement, repeated recovery and reconfiguration passed");
    return EXIT_SUCCESS;
}
#endif

#ifdef CHIP_CASE
static int test_rebuild(void)
{
    struct lr11xx_data data = {.zc.ops = &chip_ops, .zc.candidate_locked = true};
    const struct lr11xx_config board = {.tcxo_voltage_mv = 1800, .rx_boosted = true};
    const struct device dev = {&data, &board};
    const unsigned required[] = {0x010e, 0x0117, 0x0110, 0x0112, 0x012a, 0x010f,
                                 0x0213, 0x020e, 0x0111, 0x020b, 0x020f, 0x0210,
                                 0x022b, 0x0113, 0x0227};

    /* The original IRQ/status checks were active but the sleep-DIO write was
     * only logged. Reject it after reset acknowledgement and earlier writes. */
    radio.reset_status = 4;
    radio.reject_opcode = 0x012a;
    radio.reject_status = 1;
    CHECK(lora_radio_configure(&dev, lr11xx_apply_config, &modem_cfg) == -EIO);
    CHECK(radio.reset_clears == 1 && data.zc.candidate_locked && !data.common.configured);
    CHECK(!radio.armed && rx_start_mode(&dev, 0) == -EIO &&
          rx_start_mode(&dev, 1) == -EIO && rx_start_mode(&dev, 2) == -EIO);

    for (unsigned i = 0; i < sizeof(required) / sizeof(required[0]); ++i) {
        radio.reject_opcode = required[i];
        CHECK(lora_radio_configure(&dev, lr11xx_apply_config, &modem_cfg) == -EIO);
        CHECK(data.zc.candidate_locked && !data.common.configured && !radio.armed);
    }
    unsigned writes[256];
    memcpy(writes, radio.op_writes, sizeof(writes));
    radio.reject_opcode = 0xffff;
    CHECK(lora_radio_configure(&dev, lr11xx_apply_config, &modem_cfg) == 0);
    for (unsigned i = 0; i < sizeof(required) / sizeof(required[0]); ++i)
        CHECK(radio.op_writes[required[i] & 0xff] > writes[required[i] & 0xff]);
    CHECK(data.common.configured && !data.zc.candidate_locked && !radio.armed);
    CHECK(radio.reset_clears == 1 && rx_start_mode(&dev, 0) == 0 && radio.delivered == 1);
    CHECK(radio.last_rx_steps == 0); /* One hardware reception per operation. */
    puts("LR1110 recovery checks each board write and repeats all setup after rejection");
    return EXIT_SUCCESS;
}

static int test_cad_command(void)
{
    struct lr11xx_hal_context hal = {0};

    radio.cad_gate = true;
    radio.reject_opcode = 0x0218;
    radio.reject_status = 1;
    CHECK(test_write(&hal, 0x0218) == LR11XX_STATUS_ERROR);
    CHECK(radio.cad_handoffs == 1 && radio.cad_returns == 0 && radio.status_reads == 1);
    radio.reject_opcode = 0xffff;
    CHECK(test_write(&hal, 0x0218) == LR11XX_STATUS_OK);
    CHECK(radio.cad_handoffs == 2 && radio.cad_returns == 1);
    CHECK(radio.status_reads_at_return == 2 && !radio.waiting_for_busy);
    radio.fail_busy = true;
    CHECK(test_write(&hal, 0x0218) == LR11XX_STATUS_ERROR);
    CHECK(radio.cad_handoffs == 3 && radio.cad_returns == 1 && radio.status_reads == 2);
    puts("LR1110 CAD command return requires successful chip status after BUSY");
    return EXIT_SUCCESS;
}

#if IRQ_CASE
static int test_irq(void)
{
    struct lr11xx_data data = {.zc.ops = &chip_ops, .common.configured = true,
                              .common.op = LORA_RADIO_OP_RX};
    const struct device dev = {&data, &chip_cfg};
    const uint32_t done = LR11XX_SYSTEM_IRQ_RX_DONE;
    const uint32_t header = LR11XX_SYSTEM_IRQ_SYNC_WORD_HEADER_VALID;
    uint32_t irq = UINT32_MAX;

    radio.command_status = 2;
    radio.irq = done;
    radio.armed = radio.pending = true;

    if (IRQ_CASE == 1) {
        radio.irq = header;
        radio.receiving = true;
        radio.irq_on_clear = done;
        CHECK(lr11xx_irq_get(&dev, &irq) == 0);
        CHECK(irq == (header | done) && radio.clear_writes == 2);
        CHECK(radio.irq == 0 && radio.irq_notes == 1 && radio.last_reported == irq);
    } else if (IRQ_CASE == 2) {
        radio.fail_irq_read = 1;
        CHECK(lr11xx_irq_get(&dev, &irq) == -EIO);
        CHECK(radio.irq == done && radio.clear_writes == 0 && irq == UINT32_MAX);
        CHECK(lr11xx_irq_get(&dev, &irq) == -EIO && radio.clear_writes == 0);
    } else if (IRQ_CASE == 3) {
        const unsigned status[] = {0, 1, 3, 4, 8, 2, 2};
        for (unsigned i = 0; i < sizeof(status) / sizeof(status[0]); ++i) {
            radio.command_status = status[i];
            radio.reset_status = i == 5 ? 4 : 0;
            radio.irq = i == 6 ? (done | (1UL << 31)) : done;
            data.common.configured = true;
            data.zc.candidate_locked = false;
            CHECK(lr11xx_irq_get(&dev, &irq) == -EIO);
            CHECK(radio.clear_writes == 0 && irq == UINT32_MAX);
            CHECK(radio.irq_losses == i + 1);
        }
    } else if (IRQ_CASE == 4) {
        CHECK(lr11xx_irq_get(&dev, &irq) == 0 && irq == done);
        CHECK(radio.clear_writes == 1 && radio.irq_notes == 1);
        CHECK(lr11xx_irq_get(&dev, &irq) == 0 && irq == 0);
        CHECK(radio.clear_writes == 1 && radio.irq_notes == 1);
        radio.irq = done;
        radio.pending = true;
        CHECK(lr11xx_irq_get(&dev, &irq) == 0 && irq == done);
        CHECK(radio.clear_writes == 2 && radio.irq_notes == 2);
    } else {
        radio.irq_clear_stuck = header;
        CHECK(lr11xx_irq_get(&dev, &irq) == -EIO);
        CHECK(irq == UINT32_MAX && radio.irq_notes == 0 && (radio.cleared_irq & done));
        CHECK(radio.clear_writes == 5);
    }
    if (IRQ_CASE == 2 || IRQ_CASE == 3 || IRQ_CASE == 5) {
        CHECK(data.zc.candidate_locked && !data.common.configured && !radio.armed);
        CHECK(radio.irq_notes == 0 && radio.irq_losses != 0);
    }
    puts("LR1110 IRQ evidence, selective clear and bounded handling passed");
    return EXIT_SUCCESS;
}
#endif

#if IRQ_CASE == 6
static int test_separate_header_error(void)
{
    const uint32_t header_error = LR11XX_SYSTEM_IRQ_HEADER_ERROR;
    const uint32_t done = LR11XX_SYSTEM_IRQ_RX_DONE;
    uint8_t byte = 0;
    int16_t rssi;
    int8_t snr;

    for (unsigned scenario = 0; scenario < 4; ++scenario) {
        struct lr11xx_data data = {.zc.ops = &chip_ops, .common.configured = true,
                                  .common.op = LORA_RADIO_OP_RX};
        const struct device dev = {&data, &chip_cfg};
        uint32_t irq;

        memset(&radio, 0, sizeof(radio));
        radio.command_status = 2;
        radio.irq = header_error;
        radio.armed = radio.pending = radio.receiving = true;
        CHECK(lr11xx_irq_get(&dev, &irq) == 0 && irq == 0 && radio.receiving);
        CHECK(radio.clear_writes == 1 && radio.last_clear ==
              (header_error | LR11XX_SYSTEM_IRQ_CMD_ERROR));
        CHECK(lr11xx_irq_get(&dev, &irq) == 0 && irq == 0 && radio.clear_writes == 1);
        CHECK(radio.buffer_clears == 0 && radio.op_writes[LR11XX_SYSTEM_SET_STANDBY_OC & 0xff] == 0);

        if (scenario == 3) {
            /* End the old operation and arm the next one before any RX_DONE. */
            CHECK(lr11xx_stop(&dev, LORA_RADIO_OP_RX) == 0);
            CHECK(lr11xx_sleep(&dev) == 0);
            CHECK(lr11xx_rx_start(&dev, 0) == 0 && radio.last_rx_steps == 0);
            radio.op_writes[LR11XX_SYSTEM_SET_STANDBY_OC & 0xff] = 0;
        }

        radio.irq = done;
        radio.pending = true;
        radio.receiving = false;
        CHECK(lr11xx_irq_get(&dev, &irq) == 0 && irq == done);
        CHECK(radio.last_clear == (done | LR11XX_SYSTEM_IRQ_CMD_ERROR));
        if (scenario == 1) {
            radio.reject_opcode = LR11XX_SYSTEM_SET_STANDBY_OC;
            radio.reject_status = LR11XX_SYSTEM_CMD_STATUS_DATA;
        }
        radio.fail_buffer_clear = scenario == 2;
        const int length = lr11xx_rx_read(&dev, irq, &byte, 1, &rssi, &snr);
        CHECK(radio.buffer_reads == 1 && radio.standby_at_read == 0);
        if (scenario == 1 || scenario == 2) {
            CHECK(length == -EIO && data.zc.candidate_locked && !data.common.configured);
            CHECK(radio.buffer_clears == (scenario == 2 ? 1U : 0U));
            CHECK(lr11xx_rx_start(&dev, 0) == -EIO);
            continue;
        }
        CHECK(length == 1 && byte == 0xa5 && radio.buffer_clears == 1);
        CHECK(radio.standby_at_clear == (scenario == 0 ? 1U : 0U));
        if (scenario == 0) {
            CHECK(lr11xx_rx_start(&dev, 0) == 0 && radio.last_rx_steps == 0);
            radio.irq = done;
            radio.pending = true;
            radio.receiving = false;
            CHECK(lr11xx_irq_get(&dev, &irq) == 0 && irq == done);
            CHECK(lr11xx_rx_read(&dev, irq, &byte, 1, &rssi, &snr) == 1);
            CHECK(radio.buffer_clears == 2 && radio.standby_at_clear == 1);
        }
    }
    puts("LR1110 retains separate HEADER_ERROR through RX_DONE and scopes correction to its RX");
    return EXIT_SUCCESS;
}
#endif
#endif

int main(void)
{
#if defined(CHIP_CASE)
#if IRQ_CASE == 6
    return test_separate_header_error();
#elif IRQ_CASE
    return test_irq();
#else
    if (CAD_COMMAND_CASE)
        return test_cad_command();
    return REBUILD_CASE ? test_rebuild() : RESET_CASE ? test_reset() : test_commands();
#endif
#elif defined(ROUTING_CASE)
    return test_routing();
#else
    return test_rearm();
#endif
}
