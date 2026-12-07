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
    int disarm_error;
    int verify_error;
    uint32_t prep_us;
    uint32_t spi_us;
    uint32_t edge_delay_us;
    uint32_t read_delay_us;
    uint32_t fence_delay_us;
    bool not_standby;
    bool edge_on_stop;
    unsigned disarms;
    unsigned fences;
    unsigned verifies;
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
    k_busy_wait(bus.prep_us);
    return bus.prep_error;
}

static int trigger(const struct device *dev)
{
    zassert_true(zp_hw_cad_command_allowed(dev));
    zassert_false(zp_hw_cad_command_allowed(foreign));
    zassert_true(zp_hw_mark_trigger(dev));
    zassert_false(zp_hw_cad_command_allowed(dev));
    if (bus.during_spi)
        zassert_true(zp_hw_cad_edge(dev));
    k_busy_wait(bus.spi_us);
    if (bus.trigger_error == 0)
        zp_hw_mark_command_done(dev);
    k_busy_wait(bus.edge_delay_us);
    if (bus.edge)
        zassert_true(zp_hw_cad_edge(dev));
    if (bus.duplicate)
        zassert_true(zp_hw_cad_edge(dev));
    return bus.trigger_error;
}

static int read_irq(const struct device *dev, uint32_t *irq, bool *standby)
{
    zassert_equal_ptr(dev, chip);
    k_busy_wait(bus.read_delay_us);
    *irq = bus.irq;
    *standby = !bus.not_standby;
    ++bus.snapshots;
    return bus.snapshot_error;
}

static int standby(const struct device *dev)
{
    bus.stop_us = zp_zephyr_now_us();
    zassert_equal_ptr(dev, chip);
    if (bus.late_on_stop || bus.edge_on_stop)
        zassert_true(zp_hw_cad_edge(dev));
    return bus.stop_error;
}

static int verify(const struct device *dev)
{
    zassert_equal_ptr(dev, chip);
    ++bus.verifies;
    return bus.verify_error;
}

static int disarm(const struct device *dev)
{
    zassert_equal_ptr(dev, chip);
    ++bus.disarms;
    return bus.disarm_error;
}

static int fence(const struct device *dev)
{
    zassert_equal_ptr(dev, chip);
    ++bus.fences;
    k_busy_wait(bus.fence_delay_us);
    return bus.fence_error;
}

static uint32_t minimum_us(const struct device *dev)
{
    zassert_equal_ptr(dev, chip);
    return 200;
}

static const struct zp_hw_cad_ops ops = {
    .prepare = prepare, .trigger = trigger, .read_irq = read_irq, .standby = standby,
    .verify_standby = verify, .disarm = disarm, .fence = fence, .minimum_us = minimum_us,
    .done = DONE, .detected = BUSY,
};

static int run(bool *locked)
{
    bus.dispatch_us = zp_zephyr_now_us();
    return zp_hw_cad_run(chip, &ops, 10000, bus.dispatch_us, locked);
}

static void before(void *unused)
{
    ARG_UNUSED(unused);
    memset(&bus, 0, sizeof(bus));
}

ZTEST(hardware_cad, test_token_and_valid_verdicts)
{
    struct zp_diag_counters start, end;
    zp_diag_snapshot(&start);
    bus.edge = bus.duplicate = bus.before_dispatch = true;
    bus.edge_delay_us = 600;
    bool locked = true;
    bus.irq = DONE;
    zassert_equal(run(&locked), 0);
    zassert_false(locked);
    zassert_false(zp_hw_cad_edge(chip));
    zassert_false(zp_hw_cad_command_allowed(chip));
    bus.irq = DONE | BUSY;
    zassert_equal(run(&locked), 1);
    zassert_false(locked);
    zp_diag_snapshot(&end);
    zassert_equal(end.events[ZP_DIAG_IRQ_DUPLICATE] - start.events[ZP_DIAG_IRQ_DUPLICATE], 2);
    zassert_equal(end.events[ZP_DIAG_IRQ_DROPPED] - start.events[ZP_DIAG_IRQ_DROPPED], 2);
}

ZTEST(hardware_cad, test_missing_irq_wakes_and_late_irq_cannot_resolve)
{
    struct zp_diag_counters start, end;
    zp_diag_snapshot(&start);
    bus.late_on_stop = true;
    bus.irq = DONE;
    bool locked = true;
    zassert_equal(run(&locked), -ETIMEDOUT);
    zassert_false(locked);
    zassert_true(bus.stop_us > bus.dispatch_us + 10000);
    zassert_equal(bus.snapshots, 0);
    zassert_equal(bus.verifies, 1);
    zp_diag_snapshot(&end);
    zassert_equal(end.events[ZP_DIAG_IRQ_LATE] - start.events[ZP_DIAG_IRQ_LATE], 1);
    zassert_equal(end.events[ZP_DIAG_STANDBY] - start.events[ZP_DIAG_STANDBY], 1);
}

ZTEST(hardware_cad, test_bus_faults_and_fence)
{
    bool locked = false;
    bus.edge = true;
    bus.edge_delay_us = 600;
    bus.irq = DONE;
    bus.snapshot_error = -EIO;
    zassert_equal(run(&locked), -EIO);
    zassert_true(locked);
    zassert_equal(bus.snapshots, 1);
    zassert_equal(bus.verifies, 1); /* A clean second read cannot restore integrity. */

    bus.snapshot_error = 0;
    bus.trigger_error = -ETIMEDOUT;
    bus.stop_error = -EIO;
    zassert_equal(run(&locked), -EIO);
    zassert_true(locked);

    bus.trigger_error = bus.stop_error = 0;
    bus.fence_error = -EIO;
    zassert_equal(run(&locked), -EIO);
    zassert_true(locked);

    bus.fence_error = 0;
    bus.prep_error = -EBUSY;
    zassert_equal(run(&locked), -EBUSY);
    zassert_false(locked);
}

ZTEST(hardware_cad, test_cad_dispatch_and_start_bounds)
{
    bool locked = true;
    bus.edge = true;
    bus.irq = DONE;
    bus.prep_us = 300;
    bus.spi_us = 300;

    /* Old hardware path accepted CAD_DONE in the tick of command return. */
    zassert_equal(run(&locked), -EIO);
    zassert_false(locked);
    bus.irq = DONE | BUSY;
    zassert_equal(run(&locked), -EIO);
    zassert_false(locked);

    bus.edge_delay_us = 600;
    bus.during_spi = true;
    zassert_equal(run(&locked), -EIO);
    bus.during_spi = false;
    zassert_equal(run(&locked), 1);

    bus.irq = DONE;
    bus.prep_us = 4000;
    bus.spi_us = 6500;
    zassert_equal(run(&locked), -ETIMEDOUT);
    zassert_false(locked);

    bus.prep_us = 0;
    bus.spi_us = 0;
    bus.read_delay_us = 10000;
    zassert_equal(run(&locked), -ETIMEDOUT);
    zassert_false(locked);

    bus.read_delay_us = 0;
    bus.fence_delay_us = 10000;
    zassert_equal(run(&locked), -ETIMEDOUT);
    zassert_false(locked);

    bus.fence_delay_us = 0;
    bus.prep_us = 11000;
    bus.snapshots = 0;
    zassert_equal(run(&locked), -ETIMEDOUT);
    zassert_equal(bus.snapshots, 0);
}

ZTEST(hardware_cad, test_irq_evidence_survives_failed_stop)
{
    bool locked = false;
    struct zp_diag_counters start, end;

    zp_diag_snapshot(&start);
    bus.trigger_error = -EIO;
    bus.edge_on_stop = true;
    bus.stop_error = -EIO;
    bus.irq = DONE | BUSY;
    zassert_equal(run(&locked), -EIO);
    zassert_true(locked);
    zassert_equal(bus.snapshots, 1);
    zassert_equal(bus.disarms, 1);
    zassert_equal(bus.fences, 1);
    zassert_false(zp_hw_cad_edge(chip));
    zp_diag_snapshot(&end);
    zassert_equal(end.events[ZP_DIAG_CAD_IRQ_STATUS] - start.events[ZP_DIAG_CAD_IRQ_STATUS], 1);
    zassert_equal(end.events[ZP_DIAG_CAD_BUSY], start.events[ZP_DIAG_CAD_BUSY]);

    bus.edge_on_stop = false;
    zassert_equal(zp_hw_cad_recover(chip, &ops), -EIO);
    bus.stop_error = 0;
    bus.verify_error = -EIO;
    zassert_equal(zp_hw_cad_recover(chip, &ops), -EIO);
    bus.verify_error = 0;
    zassert_equal(zp_hw_cad_recover(chip, &ops), 0);
}

ZTEST(hardware_cad, test_direct_tx_rejection)
{
    struct zp_diag_counters start, end;
    struct zp_diag_record record;
    while (zp_diag_pop(&record)) {
    }

    zp_diag_snapshot(&start);
    zassert_equal(zp_hw_refuse_tx(), -EPERM);
    zp_diag_snapshot(&end);
    zassert_equal(end.events[ZP_DIAG_SUBMIT_REFUSED] - start.events[ZP_DIAG_SUBMIT_REFUSED], 1);
#if ZP_DIAG_RING
    zassert_true(zp_diag_pop(&record));
    zassert_equal(record.cause, -EPERM);
    zassert_equal(record.operation, ZP_DIAG_TX);
    zassert_equal(record.id, 0);
    zassert_equal(record.charged_us, 0);
#endif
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
