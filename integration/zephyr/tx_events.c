/* SPDX-License-Identifier: MIT */
#include "tx_events.h"

#include <limits.h>

BUILD_ASSERT(IS_ENABLED(CONFIG_TIMEOUT_64BIT));

uint64_t zp_zephyr_now_us(void)
{
    return k_ticks_to_us_floor64(k_uptime_ticks());
}

static void watchdog_expired(struct k_timer *timer)
{
    struct zp_tx_events *events = CONTAINER_OF(timer, struct zp_tx_events, watchdog);
    k_sem_give(&events->wake);
}

void zp_tx_events_init(struct zp_tx_events *events)
{
    k_sem_init(&events->wake, 0, 1);
    k_timer_init(&events->watchdog, watchdog_expired, NULL);
}

bool zp_tx_arm(struct zp_tx_events *events, uint64_t token, uint64_t cutoff_us)
{
    /* Limit the conversion to a range where the tick multiplication and signed
     * absolute-time encoding are representable even after adding a tick.
     */
    if (!token || cutoff_us >= INT64_MAX / CONFIG_SYS_CLOCK_TICKS_PER_SEC ||
        cutoff_us < zp_zephyr_now_us()) {
        return false;
    }

    /* ceil((cutoff + 1 us) in ticks) guarantees floor(ticks in us) > cutoff. */
    const uint64_t wake_tick = k_us_to_ticks_ceil64(cutoff_us + 1);
    k_spinlock_key_t key = k_spin_lock(&events->lock);
    if (events->token) {
        k_spin_unlock(&events->lock, key);
        return false;
    }
    events->token = token;
    events->pending = false;
    events->fenced = false;
    k_spin_unlock(&events->lock, key);
    k_timer_start(&events->watchdog, K_TIMEOUT_ABS_TICKS((int64_t)wake_tick), K_NO_WAIT);
    return true;
}

bool zp_tx_publish(struct zp_tx_events *events, const zp_radio_event *event)
{
    if (!event->token || event->kind < ZP_RADIO_TX_DONE ||
        event->kind > ZP_RADIO_TX_UNCERTAIN) {
        return false;
    }

    k_spinlock_key_t key = k_spin_lock(&events->lock);
    const bool accepted = events->token == event->token &&
        (!events->pending ||
         (events->record.kind == ZP_RADIO_TX_UNCERTAIN && event->kind != ZP_RADIO_TX_UNCERTAIN));
    if (accepted) {
        events->record = *event;
        events->pending = true;
    }
    k_spin_unlock(&events->lock, key);
    if (accepted) {
        k_sem_give(&events->wake);
    }
    return accepted;
}

bool zp_tx_take(struct zp_tx_events *events, uint64_t token, uint64_t through_us,
                zp_radio_event *event)
{
    k_spinlock_key_t key = k_spin_lock(&events->lock);
    const bool ready = events->token == token && events->pending &&
        events->record.captured_us <= through_us;
    if (ready) {
        *event = events->record;
        /* Retain the record for a subsequent stop if the manager cannot
         * settle it. A later definitive capture can still replace uncertainty.
         */
    }
    k_spin_unlock(&events->lock, key);
    return ready;
}

bool zp_tx_fence(struct zp_tx_events *events, uint64_t token)
{
    k_spinlock_key_t key = k_spin_lock(&events->lock);
    const bool matches = token && events->token == token;
    if (matches) {
        events->fenced = true;
    }
    k_spin_unlock(&events->lock, key);
    return matches;
}

bool zp_tx_retire(struct zp_tx_events *events, uint64_t token, bool clock_changed,
                  uint64_t *observed_us, zp_radio_event *event)
{
    k_spinlock_key_t key = k_spin_lock(&events->lock);
    const bool retired = token && events->token == token && events->fenced;
    if (retired) {
        if (events->pending && !clock_changed) {
            *event = events->record;
        }
        events->token = 0;
        events->pending = false;
    }
    *observed_us = zp_zephyr_now_us();
    k_spin_unlock(&events->lock, key);
    if (retired) {
        k_timer_stop(&events->watchdog);
    }
    return retired;
}

bool zp_tx_stop_and_resolve(struct zp_tx_events *events, uint64_t token, bool clock_changed,
                            uint64_t *observed_us, zp_radio_event *event,
                            zp_tx_hardware_stop stop, void *context)
{
    if (!zp_tx_fence(events, token)) {
        *observed_us = zp_zephyr_now_us();
        return false;
    }
    const bool quiet = stop(context, token);
    return zp_tx_retire(events, token, clock_changed, observed_us, event) && quiet;
}
