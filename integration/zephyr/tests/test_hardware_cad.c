/* SPDX-License-Identifier: MIT */
#include <zephyr/ztest.h>

#include "hardware/cad.h"
#include "hardware/diagnostic.h"
#include "tx_events.h"

#define DONE 0x80
#define BUSY 0x100

static const struct device *const chip = (const struct device *)1;
static const struct device *const foreign = (const struct device *)2;
static struct {
    int prep_error;
    int trigger_error;
    int snapshot_error;
    int stop_error;
    int fence_error;
    uint32_t irq;
    uint64_t dispatch_us;
    uint64_t stop_us;
    bool edge;
    bool late_on_stop;
    bool duplicate;
    bool before_dispatch;
    bool during_spi;
    unsigned snapshots;
} bus;

static int prepare(const struct device *dev)
{
    zassert_equal_ptr(dev, chip);
    if (bus.before_dispatch) {
        zassert_true(zp_hw_cad_edge(dev));
        zassert_false(zp_hw_cad_edge(foreign));
    }
    return bus.prep_error;
}

static int trigger(const struct device *dev)
{
    zassert_true(zp_hw_cad_command_allowed(dev));
    zassert_false(zp_hw_cad_command_allowed(foreign));
    bus.dispatch_us = zp_zephyr_now_us();
    zp_hw_mark_trigger(dev);
    zassert_false(zp_hw_cad_command_allowed(dev));
    if (bus.during_spi)
        zassert_true(zp_hw_cad_edge(dev));
    if (bus.trigger_error == 0)
        zp_hw_mark_command_done(dev);
    if (bus.edge)
        zassert_true(zp_hw_cad_edge(dev));
    if (bus.duplicate)
        zassert_true(zp_hw_cad_edge(dev));
    return bus.trigger_error;
}

static int snapshot(const struct device *dev, uint32_t *irq)
{
    zassert_equal_ptr(dev, chip);
    *irq = bus.irq;
    ++bus.snapshots;
    return bus.snapshots == 1 ? bus.snapshot_error : 0;
}

static int stop(const struct device *dev)
{
    bus.stop_us = zp_zephyr_now_us();
    zassert_equal_ptr(dev, chip);
    if (bus.late_on_stop)
        zassert_true(zp_hw_cad_edge(dev));
    return bus.stop_error;
}

static int fence(const struct device *dev)
{
    zassert_equal_ptr(dev, chip);
    return bus.fence_error;
}

static const struct zp_hw_cad_ops ops = {
    .prepare = prepare, .trigger = trigger, .snapshot = snapshot, .stop = stop,
    .fence = fence, .done = DONE, .detected = BUSY,
};

static void before(void *unused)
{
    ARG_UNUSED(unused);
    memset(&bus, 0, sizeof(bus));
}

ZTEST(hardware_cad, test_token_and_valid_verdicts)
{
    struct zp_diag_counters start, end;
    zp_diag_snapshot(&start);
    bus.edge = bus.duplicate = bus.before_dispatch = bus.during_spi = true;
    bool locked = true;
    bus.irq = DONE;
    zassert_equal(zp_hw_cad_run(chip, &ops, 10, &locked), 0);
    zassert_false(locked);
    zassert_false(zp_hw_cad_edge(chip));
    zassert_false(zp_hw_cad_command_allowed(chip));
    bus.irq = DONE | BUSY;
    zassert_equal(zp_hw_cad_run(chip, &ops, 10, &locked), 1);
    zassert_false(locked);
    zp_diag_snapshot(&end);
    zassert_equal(end.events[ZP_DIAG_IRQ_DUPLICATE] - start.events[ZP_DIAG_IRQ_DUPLICATE], 2);
    zassert_equal(end.events[ZP_DIAG_IRQ_DROPPED] - start.events[ZP_DIAG_IRQ_DROPPED], 4);
}

ZTEST(hardware_cad, test_missing_irq_wakes_and_late_irq_cannot_resolve)
{
    struct zp_diag_counters start, end;
    zp_diag_snapshot(&start);
    bus.late_on_stop = true;
    bus.irq = DONE;
    bool locked = true;
    zassert_equal(zp_hw_cad_run(chip, &ops, 10, &locked), -ETIMEDOUT);
    zassert_false(locked);
    zassert_true(bus.stop_us > bus.dispatch_us + 10000);
    zassert_equal(bus.snapshots, 1);
    zp_diag_snapshot(&end);
    zassert_equal(end.events[ZP_DIAG_IRQ_LATE] - start.events[ZP_DIAG_IRQ_LATE], 1);
    zassert_equal(end.events[ZP_DIAG_STANDBY] - start.events[ZP_DIAG_STANDBY], 1);
}

ZTEST(hardware_cad, test_bus_faults_and_fence)
{
    bool locked = false;
    bus.edge = true;
    bus.irq = DONE;
    bus.snapshot_error = -EIO;
    zassert_equal(zp_hw_cad_run(chip, &ops, 10, &locked), -EIO);
    zassert_true(locked);
    zassert_equal(bus.snapshots, 2); /* A clean second read cannot restore integrity. */

    bus.snapshot_error = 0;
    bus.trigger_error = -ETIMEDOUT;
    bus.stop_error = -EIO;
    zassert_equal(zp_hw_cad_run(chip, &ops, 10, &locked), -EIO);
    zassert_true(locked);

    bus.trigger_error = bus.stop_error = 0;
    bus.fence_error = -EIO;
    zassert_equal(zp_hw_cad_run(chip, &ops, 10, &locked), -EIO);
    zassert_true(locked);

    bus.fence_error = 0;
    bus.prep_error = -EBUSY;
    zassert_equal(zp_hw_cad_run(chip, &ops, 10, &locked), -EBUSY);
    zassert_false(locked);
}

ZTEST(hardware_cad, test_ring_counters_and_loss)
{
    struct zp_diag_record record;
    struct zp_diag_counters start, end;
    while (zp_diag_pop(&record)) {
    }
    zp_diag_snapshot(&start);
    for (uint64_t id = 1; id <= 24; ++id) {
        const struct zp_diag_record event = {
            .kind = ZP_DIAG_NOT_SENT, .id = id, .time_us = id, .token = 17,
            .reserved_us = 100, .charged_us = 0, .cause = ZP_RADIO_DEADLINE,
            .operation = ZP_DIAG_TX,
        };
        zp_diag_record(&event);
    }
    zp_diag_snapshot(&end);
    zassert_equal(end.events[ZP_DIAG_NOT_SENT] - start.events[ZP_DIAG_NOT_SENT], 24);
#if ZP_DIAG_RING
    zassert_equal(end.lost - start.lost, 8);
    for (uint64_t id = 1; id <= 16; ++id) {
        zassert_true(zp_diag_pop(&record));
        zassert_equal(record.id, id);
        zassert_equal(record.token, 17);
        zassert_equal(record.reserved_us, 100);
        zassert_equal(record.charged_us, 0);
        zassert_equal(record.cause, ZP_RADIO_DEADLINE);
    }
#else
    zassert_equal(end.lost, start.lost);
#endif
    zassert_false(zp_diag_pop(&record));
}

ZTEST_SUITE(hardware_cad, NULL, NULL, before, NULL, NULL);
