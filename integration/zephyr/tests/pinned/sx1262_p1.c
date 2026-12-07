/* SPDX-License-Identifier: MIT */
#include <assert.h>
#include <string.h>
#define __ASSERT_NO_MSG assert

enum fault { NO_FAULT, IRQ_BUSY, IRQ_SPI, IRQ_STATUS, CAD_MODE, EARLY_EDGE, NO_EDGE,
             RECOVERY_STATUS, RECOVERY_DIO, RECOVERY_MASK, RECOVERY_STOP, RECOVERY_CLEAR,
             DISPATCH_LATE, DETECTED, RFU_CLEAR, RFU_BUSY, RFU_RECOVERY,
             RFU_IRQ_WRONG_MODE, RFU_STANDBY_WRONG_MODE, RFU_UNEXPECTED_IRQ,
             CMD_TIMEOUT, CMD_PROCESSING_ERROR, CMD_EXECUTION_FAILURE, CMD_OTHER };
static enum fault fault;
static bool pending_edge, recovering, edge_seen, busy_failed;
static unsigned stops, reads, status_reads, clears, masks;
static uint8_t rejected_status;
static const struct gpio_dt_spec busy_pin = {1};
static bool zp_hw_cad_edge(const struct device *dev);

struct spi_dt_spec { int fake; };
struct spi_buf { void *buf; size_t len; };
struct spi_buf_set { const struct spi_buf *buffers; size_t count; };
struct sx126x_hal_config {
    struct spi_dt_spec spi;
    struct gpio_dt_spec dio1, busy;
};
static const struct sx126x_hal_config radio_config = {.busy = {1}};
#define SX126X_BUSY_DEFAULT_TIMEOUT 50
#define SX126X_CMD_GET_IRQ_STATUS 0x12
#define SX126X_CMD_GET_STATUS 0xc0
#define SX126X_CMD_SET_STANDBY 0x80
#define SX126X_CMD_CLR_IRQ_STATUS 0x02
#define SX126X_CMD_SET_CAD 0xc5
#define SX126X_CMD_SET_CAD_PARAMS 0x88
#define SX126X_CMD_SET_TX 0x83
#define SX126X_CMD_SET_TX_CONTINUOUS_WAVE 0xd1
#define SX126X_CMD_SET_TX_INFINITE_PREAMBLE 0xd2
#define SX126X_CMD_SET_SLEEP 0x84
#define SX126X_STANDBY_RC 0
#define LOG_ERR(...) do {} while (0)
#define LOG_INF(...) do {} while (0)
#define LOG_MODULE_REGISTER(...)
#define LOG_LEVEL_INF 3
typedef int atomic_t;
static int atomic_get(const atomic_t *value) { return *value; }
static void atomic_set(atomic_t *value, int new_value) { *value = new_value; }
static void atomic_inc(atomic_t *value) { ++*value; }

static uint16_t sys_get_be16(const uint8_t bytes[2])
{
    return ((uint16_t)bytes[0] << 8) | bytes[1];
}

static int traced_gpio_get(const struct gpio_dt_spec *gpio)
{
    if (gpio->fake == busy_pin.fake) {
        const bool at_irq_read = edge_seen;
        if (pending_edge) {
            pending_edge = false;
            if (fault != NO_EDGE) {
                ticks += fault == EARLY_EDGE ? 1 : k_us_to_ticks_ceil64(600);
                edge_seen = zp_hw_cad_edge(&chip);
            }
        }
        printf(" B");
        if (fault == IRQ_BUSY && at_irq_read && !busy_failed) {
            busy_failed = true;
            return -ENXIO;
        }
        return 0;
    }
    printf(" D");
    return fault == RECOVERY_DIO && recovering ? -EHOSTDOWN : 0;
}

static int traced_gpio_interrupt(const struct gpio_dt_spec *gpio, int mode)
{
    printf(" G%d", mode);
    masks += mode == GPIO_INT_DISABLE;
    return mode == GPIO_INT_DISABLE && recovering && fault == RECOVERY_MASK ? -EACCES : 0;
}

#define gpio_pin_get_dt traced_gpio_get
#define gpio_pin_interrupt_configure_dt traced_gpio_interrupt
static uint64_t k_uptime_get(void) { return zp_zephyr_now_us() / 1000; }
static void k_busy_wait(unsigned us) { ticks += k_us_to_ticks_ceil64(us); }
static void k_msleep(unsigned ms) { k_busy_wait(ms * 1000); }

static int spi_transceive_dt(const struct spi_dt_spec *spi, const struct spi_buf_set *tx,
                            const struct spi_buf_set *rx)
{
    const uint8_t opcode = *(const uint8_t *)tx->buffers[0].buf;
    printf(" %02x", opcode);
    switch (opcode) {
    case SX126X_CMD_SET_STANDBY:
        recovering = ++stops > 1;
        if (recovering && fault == RECOVERY_STOP)
            return -ENODEV;
        break;
    case SX126X_CMD_SET_CAD_PARAMS:
        if (fault == DISPATCH_LATE)
            ticks += k_us_to_ticks_ceil64(12000);
        break;
    case SX126X_CMD_SET_CAD:
        pending_edge = true;
        break;
    case SX126X_CMD_CLR_IRQ_STATUS:
        ++clears;
        if (recovering && fault == RECOVERY_CLEAR)
            return -EPIPE;
        break;
    case SX126X_CMD_GET_IRQ_STATUS: {
        ++reads;
        const uint8_t reply[] = {0xaf, fault == DETECTED ? 0x2c : 0x24, fault == DETECTED, 0x80};
        memcpy(rx->buffers[0].buf, reply, sizeof(reply));
        if (fault == IRQ_SPI)
            return -EAGAIN;
        uint8_t *raw = rx->buffers[0].buf;
        if (fault == IRQ_STATUS || (fault >= RECOVERY_STATUS && fault <= RECOVERY_CLEAR))
            raw[1] = 0x20;
        if (fault == RFU_CLEAR || fault == RFU_BUSY || fault == RFU_UNEXPECTED_IRQ) {
            /* The quiet-channel pair matches the controlled Heltec capture. */
            raw[0] = 0xa2;
            raw[1] = 0xa2;
            raw[2] = fault == RFU_BUSY;
            raw[3] = fault == RFU_UNEXPECTED_IRQ ? 0x81 : 0x80;
        }
        if (fault == RFU_IRQ_WRONG_MODE)
            raw[1] = 0x52;
        if (rejected_status)
            raw[1] = rejected_status;
        break;
    }
    case SX126X_CMD_GET_STATUS: {
        ++status_reads;
        uint8_t *status = rx->buffers[1].buf;
        *status = (fault == RECOVERY_STATUS && recovering) || (fault == CAD_MODE && !recovering)
                ? 0x20 : 0x24;
        if (fault == RFU_CLEAR || fault == RFU_BUSY || fault == RFU_RECOVERY ||
            fault == RFU_UNEXPECTED_IRQ)
            *status = 0x22;
        if (fault == RFU_STANDBY_WRONG_MODE)
            *status = 0x52;
        if (rejected_status)
            *status = rejected_status;
        break;
    }
    default:
        assert(false);
    }
    return 0;
}

static int sx126x_set_standby(const struct device *dev, uint8_t mode);
static int sx126x_cad_start(const struct device *dev);
static int sx126x_zc_irq_clear(const struct device *dev, uint32_t mask);

/* DRIVER SOURCE */

static int sx126x_set_standby(const struct device *dev, uint8_t mode)
{
    return sx126x_hal_write_cmd(dev, SX126X_CMD_SET_STANDBY, &mode, 1);
}

static int sx126x_cad_start(const struct device *dev)
{
    const uint8_t params[7] = {1, 21, 10, 0, 0, 0, 0};
    const int ret = sx126x_set_standby(dev, SX126X_STANDBY_RC);
    return ret < 0 ? ret : sx126x_hal_write_cmd(dev, SX126X_CMD_SET_CAD_PARAMS, params, 7);
}

static int sx126x_zc_irq_clear(const struct device *dev, uint32_t mask)
{
    const uint8_t bytes[] = {mask >> 8, mask & 0xff};
    return sx126x_hal_write_cmd(dev, SX126X_CMD_CLR_IRQ_STATUS, bytes, sizeof(bytes));
}

static uint32_t minimum_us(const struct device *dev) { return 200; }

static const struct zp_hw_cad_ops ops = {
    .prepare = sx126x_candidate_prepare, .trigger = sx126x_candidate_trigger,
    .read_irq = sx126x_candidate_read_irq, .standby = sx126x_zc_cad_stop,
    .verify_standby = sx126x_candidate_verify_standby, .disarm = sx126x_candidate_disarm,
    .fence = sx126x_candidate_fence, .minimum_us = minimum_us, .done = 0x80, .detected = 0x100,
};

static int run(bool *locked)
{
    const uint64_t dispatch = zp_zephyr_now_us();
#ifdef ZP_SX1262_P1
    struct zp_p1_cad trace;
    zp_p1_cad_begin(&trace, &chip, dispatch, 10000);
#endif
    const int result = zp_hw_cad_run(&chip, &ops, 10000, dispatch, locked);
#ifdef ZP_SX1262_P1
    zp_p1_cad_end(result, *locked);
#endif
    printf(" rc=%d lock=%d ticks=%llu mask=%u clear=%u read=%u\n", result, *locked,
           (unsigned long long)ticks, masks, clears, reads);
    if (*locked) {
        const enum fault saved = fault;
        fault = RECOVERY_STATUS;
        for (unsigned attempt = 0; attempt < 3; ++attempt)
            CHECK(zp_hw_cad_recover(&chip, &ops) == -EIO);
        fault = NO_FAULT;
        CHECK(zp_hw_cad_recover(&chip, &ops) == 0);
        fault = saved;
    }
    return result;
}

static int check_status_fix(bool fixed)
{
    if (fault == RFU_RECOVERY) {
        CHECK(zp_hw_cad_recover(&chip, &ops) == (fixed ? 0 : -EIO));
        CHECK(stops == 1 && masks == 1 && status_reads == 1 && clears == 1);
        return EXIT_SUCCESS;
    }
    if (fault >= CMD_TIMEOUT) {
        const uint8_t statuses[] = {0x26, 0x28, 0x2a, 0x2e};
        rejected_status = statuses[fault - CMD_TIMEOUT];
        uint32_t irq = UINT32_MAX;
        CHECK(sx126x_candidate_irq(&chip, &irq) == -EIO && irq == UINT32_MAX);
        CHECK(sx126x_candidate_verify_standby(&chip) == -EIO);
        return EXIT_SUCCESS;
    }

    bool locked = false;
    const int rc = run(&locked);
    if (fault == RFU_CLEAR || fault == RFU_BUSY) {
        CHECK(rc == (fixed ? (fault == RFU_BUSY) : -EIO));
        CHECK(locked == !fixed);
        if (fixed)
            CHECK(stops == 1 && masks == 2 && status_reads == 1 && clears == 2 && reads == 1);
        return EXIT_SUCCESS;
    }
    CHECK(rc == -EIO);
    CHECK(locked == (fault != RFU_UNEXPECTED_IRQ || !fixed));
    return EXIT_SUCCESS;
}

int main(int argc, char **argv)
{
    CHECK(argc == 2 || argc == 3);
    fault = atoi(argv[1]);
    CHECK(fault >= NO_FAULT && fault <= CMD_OTHER);
    if (fault >= RFU_CLEAR) {
        CHECK(argc == 3);
        return check_status_fix(strcmp(argv[2], "fixed") == 0);
    }
    const uint8_t coupled_cad[7] = {1, 21, 10, 0x10, 0, 0, 0};
    CHECK(sx126x_hal_write_cmd(&chip, SX126X_CMD_SET_TX, NULL, 0) == -EPERM);
    CHECK(sx126x_hal_write_cmd(&chip, SX126X_CMD_SET_TX_CONTINUOUS_WAVE, NULL, 0) == -EPERM);
    CHECK(sx126x_hal_write_cmd(&chip, SX126X_CMD_SET_TX_INFINITE_PREAMBLE, NULL, 0) == -EPERM);
    CHECK(sx126x_hal_write_cmd(&chip, SX126X_CMD_SET_CAD_PARAMS, coupled_cad, sizeof(coupled_cad)) == -EPERM);
    bool locked = false;
    const int rc = run(&locked);
    const bool lost = fault >= IRQ_BUSY && fault <= IRQ_STATUS;
    const bool stop_failed = fault >= RECOVERY_STATUS && fault <= RECOVERY_CLEAR;
    const int expected = fault == NO_FAULT ? 0 : fault == DETECTED ? 1 :
        fault == NO_EDGE || fault == DISPATCH_LATE ? -ETIMEDOUT : -EIO;
    CHECK(rc == expected && locked == (lost || stop_failed));
#ifdef ZP_SX1262_P1
    CHECK(atomic_get(&cad_ready) == (expected < 0));
    CHECK(atomic_get(&recovery_ready) == locked);
    if (expected >= 0)
        return EXIT_SUCCESS;
    CHECK(first_cad.token == 1 && first_cad.returned == expected);
    CHECK(first_cad.minimum == 200 && first_cad.cutoff - first_cad.dispatch == 10000);
    CHECK(first_cad.params_valid && first_cad.params[0] == 1);
    const struct zp_p1_step *irq = &first_cad.steps[ZP_P1_IRQ];
    if (fault == IRQ_BUSY)
        CHECK(first_cad.first == ZP_P1_IRQ && irq->rc[ZP_P1_BUSY_PRE] == -ENXIO &&
              !(irq->seen & (1U << ZP_P1_SPI)) && irq->raw_len == 0);
    if (fault == IRQ_SPI)
        CHECK(first_cad.first == ZP_P1_IRQ && irq->rc[ZP_P1_SPI] == -EAGAIN &&
              irq->raw_len == 0);
    if (fault == IRQ_STATUS || stop_failed) {
        CHECK(first_cad.first == ZP_P1_IRQ && irq->rc[ZP_P1_CHECK] == -EIO &&
              irq->raw_len == 4 && irq->raw[1] == 0x20 && irq->command == 0 &&
              sys_get_be16(irq->raw + 2) == 0x0080 && !first_cad.irq_valid);
    }
    if (fault == CAD_MODE)
        CHECK(first_cad.first == ZP_P1_IRQ_MODE && first_cad.irq_valid && first_cad.irq == 0x80);
    if (fault == EARLY_EDGE)
        CHECK(first_cad.first == ZP_P1_DECISION && first_cad.irq_valid &&
              first_cad.edge < first_cad.start_upper + first_cad.minimum);
    if (fault == NO_EDGE || fault == DISPATCH_LATE)
        CHECK(!first_cad.edge_valid && !first_cad.irq_valid);
    if (locked) {
        CHECK(first_recovery.token == 1 && first_recovery.cause == -EIO);
        CHECK(first_recovery.origin == (stop_failed ? ZP_P1_CAD_STOP : ZP_P1_CONFIG_LOCKED));
        const struct zp_p1_step *steps = first_recovery.steps;
        CHECK(steps[0].us <= steps[1].us && steps[1].us <= steps[2].us &&
              steps[2].us <= steps[3].us);
        const struct zp_p1_step *status = &steps[ZP_P1_STATUS - ZP_P1_CAD_STAGES];
        CHECK(status->raw_len == 1);
        CHECK(status->raw[0] == (stop_failed && fault != RECOVERY_STATUS ? 0x24 : 0x20));
        if (fault == RECOVERY_DIO)
            CHECK(steps[4].rc[ZP_P1_GPIO_LEVEL] == -EHOSTDOWN && steps[4].rc[ZP_P1_RESULT] == -EIO);
        if (fault == RECOVERY_MASK)
            CHECK(steps[1].rc[ZP_P1_RESULT] == -EACCES);
        if (fault == RECOVERY_STOP)
            CHECK(steps[0].rc[ZP_P1_SPI] == -ENODEV && steps[0].rc[ZP_P1_RESULT] == -ENODEV);
        if (fault == RECOVERY_CLEAR)
            CHECK(steps[3].rc[ZP_P1_RESULT] == -EPIPE && !steps[4].seen);
        CHECK(atomic_get(&later_recovery) == (stop_failed ? 3 : 2));
    }
    unsigned exported = 0;
    while (zp_p1_export())
        CHECK(++exported <= ZP_P1_RECOVERY_END + 5);
    CHECK(exported >= 3 && !zp_p1_export());
#endif
    return EXIT_SUCCESS;
}
