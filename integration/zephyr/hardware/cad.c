/* SPDX-License-Identifier: MIT */
#include "cad.h"
#include "cad_timing.h"
#include "diagnostic.h"
#include "tx_events.h"

#include <errno.h>

static struct k_spinlock lock;
static K_SEM_DEFINE(edge_wake, 0, 1);
static struct {
    const struct device *owner;
    uint64_t token;
    uint64_t edge_us;
    uint64_t cutoff_us;
    uint64_t start_upper_us;
    bool handed_off;
    bool captured;
    bool closing;
    bool sealed;
} capture;

/* Uptime reports a whole tick. A command return or decision can occur
 * anywhere in that tick; an IRQ timestamp can be at its beginning. */
static uint64_t now_upper_us(void)
{
    return k_ticks_to_us_ceil64((uint64_t)k_uptime_ticks() + 1U);
}

static bool can_trigger(const struct device *dev)
{
    return capture.owner && (!dev || capture.owner == dev) && !capture.handed_off &&
           !capture.closing && now_upper_us() <= capture.cutoff_us;
}

bool zp_hw_cad_command_allowed(const struct device *dev)
{
    k_spinlock_key_t key = k_spin_lock(&lock);
    const bool allowed = can_trigger(dev);
    k_spin_unlock(&lock, key);
    return allowed;
}

bool zp_hw_mark_trigger(const struct device *dev)
{
    k_spinlock_key_t key = k_spin_lock(&lock);
    const bool arm = can_trigger(dev);
    const uint64_t token = capture.token;
    if (arm)
        capture.handed_off = true;
    k_spin_unlock(&lock, key);
    if (arm)
        zp_diag_note(ZP_DIAG_CAD_HANDOFF, ZP_DIAG_CAD, token, zp_zephyr_now_us(), 0);
    return arm;
}

void zp_hw_mark_command_done(const struct device *dev)
{
    k_spinlock_key_t key = k_spin_lock(&lock);
    const bool match = capture.owner && (!dev || capture.owner == dev) &&
                       capture.handed_off && capture.start_upper_us == UINT64_MAX;
    const uint64_t token = capture.token;
    if (match)
        capture.start_upper_us = now_upper_us();
    k_spin_unlock(&lock, key);
    if (match)
        zp_diag_note(ZP_DIAG_CAD_COMMAND_DONE, ZP_DIAG_CAD, token, zp_zephyr_now_us(), 0);
}

bool zp_hw_cad_edge(const struct device *dev)
{
    k_spinlock_key_t key = k_spin_lock(&lock);
    if (capture.owner != dev) {
        k_spin_unlock(&lock, key);
        return false;
    }

    const uint64_t now = zp_zephyr_now_us();
    const uint64_t token = capture.token;
    enum zp_diag_kind kind = ZP_DIAG_IRQ_DROPPED;
    if (now > capture.cutoff_us) {
        kind = ZP_DIAG_IRQ_LATE;
    } else if (capture.handed_off && !capture.sealed) {
        if (capture.captured) {
            kind = ZP_DIAG_IRQ_DUPLICATE;
        } else {
            capture.edge_us = now;
            capture.captured = true;
            kind = ZP_DIAG_IRQ_CAPTURED;
            k_sem_give(&edge_wake);
        }
    }
    k_spin_unlock(&lock, key);
    zp_diag_note(kind, ZP_DIAG_CAD, token, now, 0);
    return true;
}

void zp_hw_io_error(int cause, bool busy)
{
    k_spinlock_key_t key = k_spin_lock(&lock);
    const bool owned = capture.owner != NULL;
    const uint64_t token = owned ? capture.token : 0;
    k_spin_unlock(&lock, key);
    zp_diag_note(busy ? ZP_DIAG_BUSY_ERROR : ZP_DIAG_SPI_ERROR,
                 owned ? ZP_DIAG_CAD : ZP_DIAG_IDLE, token, zp_zephyr_now_us(), cause);
}

int zp_hw_dio_arm(const struct gpio_dt_spec *dio)
{
    int ret = gpio_pin_interrupt_configure_dt(dio, GPIO_INT_EDGE_TO_ACTIVE);
    if (ret == 0) {
        const int level = gpio_pin_get_dt(dio);
        if (level != 0) {
            gpio_pin_interrupt_configure_dt(dio, GPIO_INT_DISABLE);
            ret = level < 0 ? level : -EIO;
        }
    }
    return ret;
}

int zp_hw_refuse_tx(void)
{
    zp_diag_note(ZP_DIAG_SUBMIT_REFUSED, ZP_DIAG_TX, 0, zp_zephyr_now_us(), -EPERM);
    return -EPERM;
}

int zp_hw_cad_run(const struct device *dev, const struct zp_hw_cad_ops *ops, uint32_t budget_us,
                  uint64_t dispatch_us, bool *locked)
{
    const uint32_t minimum_us = ops->minimum_us(dev);
    const uint64_t limit_us = INT64_MAX / CONFIG_SYS_CLOCK_TICKS_PER_SEC;
    if (!budget_us || !minimum_us || dispatch_us >= limit_us - budget_us)
        return -EINVAL;
    const uint64_t cutoff_us = dispatch_us + budget_us;

    k_spinlock_key_t key = k_spin_lock(&lock);
    if (capture.owner || capture.token == UINT64_MAX) {
        k_spin_unlock(&lock, key);
        return -EBUSY;
    }
    capture.owner = dev;
    const uint64_t token = ++capture.token;
    capture.cutoff_us = cutoff_us;
    capture.start_upper_us = UINT64_MAX;
    capture.handed_off = false;
    capture.captured = false;
    capture.closing = false;
    capture.sealed = false;
    k_spin_unlock(&lock, key);
    k_sem_reset(&edge_wake);
    zp_diag_note(ZP_DIAG_CAD_START, ZP_DIAG_CAD, token, dispatch_us, 0);

    int result = ops->prepare(dev);
    if (result == 0) {
        result = zp_hw_cad_command_allowed(dev) ? ops->trigger(dev) : -ETIMEDOUT;
    }
    if (result == 0 && capture.start_upper_us == UINT64_MAX)
        result = -EIO;
    if (result == 0) {
        /* Wake without an IRQ on the first tick strictly after the inclusive limit. */
        const uint64_t wake_tick = k_us_to_ticks_ceil64(cutoff_us + 1);
        k_sem_take(&edge_wake, K_TIMEOUT_ABS_TICKS((int64_t)wake_tick));
    }

    key = k_spin_lock(&lock);
    capture.closing = true;
    const bool captured = capture.captured;
    const uint64_t edge_us = capture.edge_us;
    k_spin_unlock(&lock, key);

    bool standby = false;
    bool integrity_lost = false;
    uint32_t irq = 0;
    if (captured) {
        integrity_lost = ops->read_irq(dev, &irq, &standby) < 0;
        if (!integrity_lost)
            zp_diag_note(ZP_DIAG_CAD_IRQ_STATUS, ZP_DIAG_CAD, token, edge_us, (int32_t)irq);
    }

    if (result == 0) {
        if (!captured || !zp_cad_decision_in_window(now_upper_us(), dispatch_us, budget_us))
            result = -ETIMEDOUT;
        else if (integrity_lost || !standby ||
                 !zp_cad_edge_in_window(edge_us, capture.start_upper_us, minimum_us, cutoff_us) ||
                 (irq != ops->done && irq != (ops->done | ops->detected)))
            result = -EIO;
        else
            result = (irq & ops->detected) != 0;
    }

    /* Stop with capture still open. Mask DIO before retiring the first
     * edge, and preserve its word before verify or clear can consume it. */
    const int stopped = result < 0 ? ops->standby(dev) : 0;
    const int disarmed = ops->disarm(dev);
    key = k_spin_lock(&lock);
    capture.sealed = true;
    const bool captured_on_stop = !captured && capture.captured;
    const uint64_t stop_edge_us = capture.edge_us;
    k_spin_unlock(&lock, key);
    if (captured_on_stop) {
        integrity_lost = ops->read_irq(dev, &irq, &standby) < 0;
        if (!integrity_lost)
            zp_diag_note(ZP_DIAG_CAD_IRQ_STATUS, ZP_DIAG_CAD, token, stop_edge_us, (int32_t)irq);
    }
    if (result < 0) {
        const int verified = ops->verify_standby(dev);
        standby = stopped == 0 && verified == 0;
    }
    const bool fenced = ops->fence(dev) == 0;
    const bool quiet = standby && disarmed == 0 && fenced;
    if (result >= 0 && !zp_cad_decision_in_window(now_upper_us(), dispatch_us, budget_us))
        result = -ETIMEDOUT;
    const uint64_t observed_us = zp_zephyr_now_us();
    key = k_spin_lock(&lock);
    capture.owner = NULL;
    k_spin_unlock(&lock, key);

    const enum zp_diag_kind kind =
        result == 0 ? ZP_DIAG_CAD_CLEAR : result == 1 ? ZP_DIAG_CAD_BUSY :
        result == -ETIMEDOUT ? ZP_DIAG_CAD_TIMEOUT : ZP_DIAG_CAD_ERROR;
    zp_diag_note(kind, ZP_DIAG_CAD, token, observed_us, result);
    *locked = !quiet || integrity_lost;
    zp_diag_note(*locked ? ZP_DIAG_LOCKED : ZP_DIAG_STANDBY, ZP_DIAG_CAD, token,
                 observed_us, *locked ? -EIO : 0);
    if (!*locked && result < 0)
        zp_diag_note(ZP_DIAG_RECOVERY, ZP_DIAG_CAD, token, observed_us, result);
    return *locked ? -EIO : result;
}

int zp_hw_cad_recover(const struct device *dev, const struct zp_hw_cad_ops *ops)
{
    const int stopped = ops->standby(dev);
    const int disarmed = ops->disarm(dev);
    const int verified = ops->verify_standby(dev);
    const int fenced = ops->fence(dev);
    const int result = (stopped || disarmed || verified || fenced) ? -EIO : 0;

    zp_diag_note(result ? ZP_DIAG_LOCKED : ZP_DIAG_RECOVERY,
                 ZP_DIAG_CONFIG, 0, zp_zephyr_now_us(), result);
    return result;
}

void zp_hw_lr1110_reset_seen(uint8_t reset)
{
    /* A positive CONFIG recovery cause carries the raw LR1110 ResetStatus. */
    zp_diag_note(ZP_DIAG_RECOVERY, ZP_DIAG_CONFIG, 0, zp_zephyr_now_us(), reset);
}

void zp_hw_lr1110_irq_lost(int cause)
{
    zp_diag_note(ZP_DIAG_IRQ_DROPPED, ZP_DIAG_RX, 0, zp_zephyr_now_us(), cause);
}
