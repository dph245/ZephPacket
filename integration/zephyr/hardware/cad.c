/* SPDX-License-Identifier: MIT */
#include "cad.h"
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
    uint32_t duration_us;
    bool dispatched;
    bool command_done;
    bool captured;
} capture;

bool zp_hw_cad_command_allowed(const struct device *dev)
{
    k_spinlock_key_t key = k_spin_lock(&lock);
    const bool allowed = capture.owner && (!dev || capture.owner == dev) && !capture.dispatched;
    k_spin_unlock(&lock, key);
    return allowed;
}

void zp_hw_mark_trigger(const struct device *dev)
{
    k_spinlock_key_t key = k_spin_lock(&lock);
    const bool arm = capture.owner && (!dev || capture.owner == dev) && !capture.dispatched;
    const uint64_t now = zp_zephyr_now_us();
    const uint64_t token = capture.token;
    if (arm) {
        capture.dispatched = true;
    }
    k_spin_unlock(&lock, key);
    if (arm)
        zp_diag_note(ZP_DIAG_CAD_START, ZP_DIAG_CAD, token, now, 0);
}

void zp_hw_mark_command_done(const struct device *dev)
{
    k_spinlock_key_t key = k_spin_lock(&lock);
    const bool match = capture.owner && (!dev || capture.owner == dev) &&
                       capture.dispatched && !capture.command_done;
    const uint64_t now = zp_zephyr_now_us();
    const uint64_t token = capture.token;
    if (match) {
        capture.cutoff_us = now + capture.duration_us;
        capture.command_done = true;
    }
    k_spin_unlock(&lock, key);
    if (match)
        zp_diag_note(ZP_DIAG_CAD_COMMAND_DONE, ZP_DIAG_CAD, token, now, 0);
}

bool zp_hw_cad_edge(const struct device *dev)
{
    k_spinlock_key_t key = k_spin_lock(&lock);
    const bool owned = capture.owner == dev;
    if (!owned) {
        k_spin_unlock(&lock, key);
        return false;
    }

    const uint64_t now = zp_zephyr_now_us();
    const uint64_t token = capture.token;
    enum zp_diag_kind kind = ZP_DIAG_IRQ_DROPPED;
    if (capture.command_done) {
        if (now > capture.cutoff_us) {
            kind = ZP_DIAG_IRQ_LATE;
        } else if (capture.captured) {
            kind = ZP_DIAG_IRQ_DUPLICATE;
        } else {
            capture.edge_us = now;
            capture.captured = true;
            kind = ZP_DIAG_IRQ_CAPTURED;
        }
    }
    if (kind == ZP_DIAG_IRQ_CAPTURED)
        k_sem_give(&edge_wake);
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

static bool wait_for_edge(void)
{
    /* Only the executor writes the deadline. The ISR reads it under lock.
     * With no IRQ, expire on the first representable tick AFTER the cutoff. */
    const uint64_t wake_tick = k_us_to_ticks_ceil64(capture.cutoff_us + 1);
    k_sem_take(&edge_wake, K_TIMEOUT_ABS_TICKS((int64_t)wake_tick));
    k_spinlock_key_t key = k_spin_lock(&lock);
    const bool captured = capture.captured;
    k_spin_unlock(&lock, key);
    return captured;
}

int zp_hw_cad_run(const struct device *dev, const struct zp_hw_cad_ops *ops, uint32_t timeout_ms,
                  bool *locked)
{
    if (!timeout_ms || timeout_ms > UINT32_MAX / 1000)
        return -EINVAL;

    k_spinlock_key_t key = k_spin_lock(&lock);
    if (capture.owner || capture.token == UINT64_MAX) {
        k_spin_unlock(&lock, key);
        return -EBUSY;
    }
    capture.owner = dev;
    const uint64_t token = ++capture.token;
    capture.dispatched = false;
    capture.command_done = false;
    capture.captured = false;
    capture.duration_us = timeout_ms * 1000;
    k_spin_unlock(&lock, key);
    k_sem_reset(&edge_wake);

    int result = ops->prepare(dev);
    if (result == 0)
        result = ops->trigger(dev);
    if (result == 0 && !capture.command_done)
        result = -EIO;
    const bool timed_out = result == 0 && !wait_for_edge();
    if (timed_out)
        result = -ETIMEDOUT;
    bool integrity_lost = false;

    uint32_t irq = 0;
    if (result == 0) {
        result = ops->snapshot(dev, &irq);
        integrity_lost = result < 0;
        if (result == 0 && irq != ops->done && irq != (ops->done | ops->detected))
            result = -EIO;
        if (result == 0)
            result = (irq & ops->detected) != 0;
    }

    /* Keep this token visible throughout stop and clear. The snapshot, if
     * valid, remains available even when cleanup fails. */
    const int stopped = result < 0 ? ops->stop(dev) : 0;
    uint32_t ignored_irq;
    const bool quiet = (result >= 0 ||
                        (stopped == 0 && ops->snapshot(dev, &ignored_irq) == 0)) &&
                       ops->fence(dev) == 0;
    key = k_spin_lock(&lock);
    const uint64_t observed_us = zp_zephyr_now_us();
    capture.owner = NULL;
    k_spin_unlock(&lock, key);
    const enum zp_diag_kind kind =
        result == 0 ? ZP_DIAG_CAD_CLEAR : result == 1 ? ZP_DIAG_CAD_BUSY :
        timed_out ? ZP_DIAG_CAD_TIMEOUT : ZP_DIAG_CAD_ERROR;
    zp_diag_note(kind, ZP_DIAG_CAD, token, observed_us, result);
    zp_diag_note(quiet ? ZP_DIAG_STANDBY : ZP_DIAG_LOCKED, ZP_DIAG_CAD, token,
                 observed_us, quiet ? 0 : -EIO);
    if (quiet && result < 0)
        zp_diag_note(ZP_DIAG_RECOVERY, ZP_DIAG_CAD, token, observed_us, result);
    *locked = !quiet || integrity_lost;
    if (quiet && integrity_lost)
        zp_diag_note(ZP_DIAG_LOCKED, ZP_DIAG_CAD, token, observed_us, result);
    return quiet ? result : -EIO;
}
