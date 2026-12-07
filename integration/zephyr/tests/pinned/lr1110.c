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
#define CLAMP(x, lo, hi) ((x) < (lo) ? (lo) : (x) > (hi) ? (hi) : (x))
#define GPIO_INT_DISABLE 0
#define GPIO_INT_EDGE_RISING 1
#define GPIO_INT_EDGE_TO_ACTIVE 1
#define LR11XX_SYSTEM_IRQ_ALL_MASK UINT32_MAX
#define LR11XX_SYSTEM_IRQ_CMD_ERROR 1U
#define LR11XX_SYSTEM_STANDBY_CFG_RC 0
#define LR11XX_SYSTEM_CMD_STATUS_OK 2
#define LR11XX_SYSTEM_CMD_STATUS_DATA 3
#define LR11XX_SYSTEM_CHIP_MODE_RX 5
#define LR11XX_STATUS_OK 0
#define LR11XX_STATUS_ERROR 1
#define LR11XX_HAL_STATUS_OK 0
#define LR11XX_RADIO_RX_DUTY_CYCLE_MODE_RX 0
enum lora_radio_op { LORA_RADIO_OP_RX, LORA_RADIO_OP_CONFIG };
struct gpio_dt_spec { int unused; };

struct lr11xx_config { int pa_duty_cycle, pa_hp_sel; };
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
};
struct lora_radio_zc_ops { struct zp_hw_cad_ops candidate_cad; };
struct lora_radio_zc {
    const struct lora_radio_zc_ops *ops;
    bool candidate_locked;
};
struct lora_radio_data { bool configured; int lock; };
typedef int (*lora_radio_config_fn)(const struct device *, const void *);
#define LORA_RADIO_ZC(dev) (&((struct lr11xx_data *)(dev)->data)->zc)

struct lr11xx_data {
    struct lora_radio_data common;
    struct lora_radio_zc zc;
    struct { struct gpio_dt_spec dio1; } hal_ctx;
    struct lora_modem_config modem_cfg;
    bool in_standby, dio1_routed, rx_boost_enabled, rx_boost_applied;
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
static uint32_t sys_get_be32(const uint8_t *bytes) { return 0; }
static int lr11xx_hal_direct_read(void *ctx, uint8_t *bytes, uint32_t length)
{
    bytes[0] = 4;
    bytes[1] = radio.receiving ? 10 : 2;
    return 0;
}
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
static int bw_enum_to_lr11xx(int value) { return value; }
static int cr_enum_to_lr11xx(int value) { return value; }
static int lr11xx_ldro(const struct lora_modem_config *mc) { return 0; }
static void lr11xx_radio_set_rf_freq(void *ctx, int frequency) {}
static void lr11xx_radio_set_lora_mod_params(void *ctx, const lr11xx_radio_mod_params_lora_t *mp) {}
static void lr11xx_radio_set_lora_pkt_params(void *ctx, const lr11xx_radio_pkt_params_lora_t *pp) {}
static void lr11xx_radio_set_lora_sync_word(void *ctx, int word) {}
static void lr11xx_radio_set_pa_cfg(void *ctx, const lr11xx_radio_pa_cfg_t *pa) {}
static void lr11xx_radio_set_tx_params(void *ctx, int power, int ramp) {}
static void lr11xx_radio_cfg_rx_boosted(void *ctx, bool enabled) {}
static int lr11xx_system_set_dio_irq_params(void *ctx, uint32_t first, uint32_t second)
{
    ++radio.route_writes;
    if (radio.fail_route) {
        return LR11XX_STATUS_ERROR;
    }
    radio.route = (first & LR11XX_SYSTEM_IRQ_RX_DONE) != 0;
    return 0;
}

static void lora_radio_zc_rx_reset(const struct device *dev) {}
static uint32_t zc_lora_ms_to_steps24(uint32_t ms, uint32_t ticks) { return 100; }
static uint32_t lr11xx_cad_rx_timeout_steps(struct lr11xx_data *data) { return 500; }

static int lr11xx_radio_set_rx_with_timeout_in_rtc_step(void *ctx, uint32_t steps)
{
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
    return 0;
}
static void k_mutex_lock(int *lock, int timeout) {}
static void k_mutex_unlock(int *lock) {}
static int lora_radio_op_begin(const struct device *dev, enum lora_radio_op op) { return 0; }
static void lora_radio_op_end(const struct device *dev, int status) {}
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

    for (unsigned mode = 0; mode < 4; ++mode) {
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

int main(void)
{
#ifdef ROUTING_CASE
    return test_routing();
#else
    return test_rearm();
#endif
}
