/* SPDX-License-Identifier: MIT */
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include "cad_timing.h"

#define CHECK(test) do { if (!(test)) { fprintf(stderr, "%s:%d: %s\n", \
    __FILE__, __LINE__, #test); return EXIT_FAILURE; } } while (0)
#define USEC 1000000U
#define RATE CONFIG_SYS_CLOCK_TICKS_PER_SEC
#define K_SEM_DEFINE(name, value, limit) int name = value
#define K_TIMEOUT_ABS_TICKS(ticks) (ticks)
#define GPIO_INT_DISABLE 0
#define GPIO_INT_EDGE_TO_ACTIVE 1

struct device { int fake; };
struct gpio_dt_spec { int fake; };
struct k_spinlock { int fake; };
typedef int k_spinlock_key_t;
enum zp_diag_operation { ZP_DIAG_IDLE, ZP_DIAG_CAD, ZP_DIAG_TX, ZP_DIAG_RX, ZP_DIAG_CONFIG };
enum zp_diag_kind {
    ZP_DIAG_CAD_START, ZP_DIAG_CAD_HANDOFF, ZP_DIAG_CAD_COMMAND_DONE, ZP_DIAG_IRQ_DROPPED,
    ZP_DIAG_IRQ_LATE, ZP_DIAG_IRQ_DUPLICATE, ZP_DIAG_IRQ_CAPTURED, ZP_DIAG_BUSY_ERROR,
    ZP_DIAG_SPI_ERROR, ZP_DIAG_SUBMIT_REFUSED, ZP_DIAG_CAD_IRQ_STATUS, ZP_DIAG_CAD_CLEAR,
    ZP_DIAG_CAD_BUSY, ZP_DIAG_CAD_ERROR, ZP_DIAG_CAD_TIMEOUT, ZP_DIAG_STANDBY,
    ZP_DIAG_LOCKED, ZP_DIAG_RECOVERY,
};
static const struct device chip = {0};
static uint64_t ticks = 11;
static unsigned cleared, busy;
static uint64_t k_uptime_ticks(void) { return ticks; }
static uint64_t k_ticks_to_us_ceil64(uint64_t t) { return (t * USEC + RATE - 1) / RATE; }
static uint64_t zp_zephyr_now_us(void) { return ticks * USEC / RATE; }
static uint64_t k_us_to_ticks_ceil64(uint64_t us) { return (us * RATE + USEC - 1) / USEC; }
static int k_spin_lock(struct k_spinlock *lock) { return 0; }
static void k_spin_unlock(struct k_spinlock *lock, int key) {}
static void k_sem_reset(int *sem) { *sem = 0; }
static void k_sem_give(int *sem) { *sem = 1; }
static int k_sem_take(int *sem, int64_t deadline)
{
    if (*sem)
        return 0;
    if (ticks < (uint64_t)deadline)
        ticks = (uint64_t)deadline;
    return -ETIMEDOUT;
}
static int gpio_pin_interrupt_configure_dt(const struct gpio_dt_spec *gpio, int mode) { return 0; }
static int gpio_pin_get_dt(const struct gpio_dt_spec *gpio) { return 0; }
static void zp_diag_note(enum zp_diag_kind kind, enum zp_diag_operation op, uint64_t token,
                         uint64_t time_us, int32_t cause)
{
    cleared += kind == ZP_DIAG_CAD_CLEAR;
    busy += kind == ZP_DIAG_CAD_BUSY;
}

/* DRIVER SOURCE */

static unsigned delay_ticks, prep_ticks, spi_ticks;
static uint32_t wire_irq;
static int prepare(const struct device *dev)
{
    ticks += prep_ticks;
    return 0;
}
static int trigger(const struct device *dev)
{
    zp_hw_mark_trigger(dev);
    ticks += spi_ticks;
    zp_hw_mark_command_done(dev);
    ticks += delay_ticks;
    zp_hw_cad_edge(dev);
    return 0;
}
static int stop(const struct device *dev) { return 0; }
static int snapshot(const struct device *dev, uint32_t *irq)
{
    *irq = wire_irq;
    return 0;
}
#if FIXED
static uint32_t minimum_us(const struct device *dev) { return 200; }
static int read_irq(const struct device *dev, uint32_t *irq, bool *standby)
{
    *standby = true;
    return snapshot(dev, irq);
}
#endif
static int run(bool *locked)
{
    const struct zp_hw_cad_ops ops = {
        .prepare = prepare, .trigger = trigger, .fence = stop, .done = 1, .detected = 2,
#if FIXED
        .read_irq = read_irq, .standby = stop, .verify_standby = stop,
        .disarm = stop, .minimum_us = minimum_us,
    };
    return zp_hw_cad_run(&chip, &ops, 10000, zp_zephyr_now_us(), locked);
#else
        .snapshot = snapshot, .stop = stop,
    };
    return zp_hw_cad_run(&chip, &ops, 10, locked);
#endif
}

int main(void)
{
    bool locked = true;
    prep_ticks = k_us_to_ticks_ceil64(300);
    spi_ticks = k_us_to_ticks_ceil64(300);
    for (wire_irq = 1; wire_irq <= 3; wire_irq += 2) {
        /* Naive subtraction of reported ticks makes this appear timely. */
        delay_ticks = k_us_to_ticks_ceil64(200);
        CHECK(run(&locked) == -EIO && !locked);
        CHECK(cleared == 0 && busy == 0);
    }
    wire_irq = 1;
    delay_ticks = k_us_to_ticks_ceil64(200) + 2;
    CHECK(run(&locked) == 0 && !locked);
    wire_irq = 3;
    CHECK(run(&locked) == 1 && !locked);

    prep_ticks = k_us_to_ticks_ceil64(4500);
    spi_ticks = k_us_to_ticks_ceil64(5700);
    CHECK(run(&locked) == -ETIMEDOUT && !locked);
    CHECK(cleared == 1 && busy == 1);
    printf("CAD conservative start, dispatch deadline, and positive controls at %u ticks/s passed\n",
           RATE);
    return EXIT_SUCCESS;
}
