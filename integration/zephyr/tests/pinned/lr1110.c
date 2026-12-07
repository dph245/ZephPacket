/* SPDX-License-Identifier: MIT */
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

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
#define LR11XX_HAL_STATUS_OK 0
#define LR11XX_RADIO_RX_DUTY_CYCLE_MODE_RX 0
enum lora_radio_op { LORA_RADIO_OP_RX };
struct gpio_dt_spec { int unused; };
struct lr11xx_config { int unused; };
struct lr11xx_data {
    struct { struct gpio_dt_spec dio1; } hal_ctx;
    bool in_standby;
};
struct device { void *data; const void *config; };
typedef struct { int command_status; } lr11xx_system_stat1_t;
typedef struct { int chip_mode; } lr11xx_system_stat2_t;

static struct {
    bool armed, pending, receiving, fail_clear, fail_enable, high_on_enable;
    unsigned commands, delivered;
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
static int lr11xx_status(int result) { return result; }
static int lr11xx_system_clear_irq_status(void *ctx, uint32_t mask)
{
    if (radio.fail_clear)
        return -EIO;
    radio.pending = false;
    return 0;
}
static int lr11xx_system_set_standby(void *ctx, int mode)
{
    radio.receiving = false;
    return 0;
}
static uint32_t sys_get_be32(const uint8_t *bytes) { return 0; }
static int lr11xx_hal_direct_read(void *ctx, uint8_t *bytes, uint32_t length)
{
    bytes[0] = 4;
    bytes[1] = 2;
    return 0;
}
static int lr11xx_system_get_status(void *ctx, lr11xx_system_stat1_t *s1,
                                    lr11xx_system_stat2_t *s2, void *unused)
{
    if (s1)
        s1->command_status = LR11XX_SYSTEM_CMD_STATUS_OK;
    if (s2)
        s2->chip_mode = LR11XX_SYSTEM_CHIP_MODE_RX;
    return 0;
}
static void lr11xx_apply_modem_config(void *data, const void *config, bool tx) {}
static void lora_radio_zc_rx_reset(const struct device *dev) {}
static uint32_t zc_lora_ms_to_steps24(uint32_t ms, uint32_t ticks) { return 100; }
static uint32_t lr11xx_cad_rx_timeout_steps(struct lr11xx_data *data) { return 500; }

static int lr11xx_radio_set_rx_with_timeout_in_rtc_step(void *ctx, uint32_t steps)
{
    ++radio.commands;
    radio.receiving = true;
    if (radio.armed && !radio.pending)
        ++radio.delivered; /* Model a first RX IRQ on command entry. */
    radio.pending = true;
    return 0;
}
static int lr11xx_radio_set_rx_duty_cycle_with_timings_in_rtc_step(
    void *ctx, uint32_t rx, uint32_t sleep, int mode)
{
    return lr11xx_radio_set_rx_with_timeout_in_rtc_step(ctx, rx);
}

/* DRIVER SOURCE */

int main(void)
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
