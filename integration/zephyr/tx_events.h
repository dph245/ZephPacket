/* SPDX-License-Identifier: MIT */
#ifndef ZP_ZEPHYR_TX_EVENTS_H
#define ZP_ZEPHYR_TX_EVENTS_H

#include <zephyr/kernel.h>
#include "zephpacket/radio.h"

struct zp_tx_events {
    struct k_spinlock lock;
    struct k_timer watchdog;
    struct k_sem wake;
    uint64_t token;
    zp_radio_event record;
    bool pending;
    bool fenced;
};

uint64_t zp_zephyr_now_us(void);
void zp_tx_events_init(struct zp_tx_events *events);

/* Executor only. Arm before any irreversible trigger, with the inclusive
 * cutoff in the uptime clock. False leaves the caller before the trigger.
 */
bool zp_tx_arm(struct zp_tx_events *events, uint64_t token, uint64_t cutoff_us);
/* ISR-safe. The backend supplies affirmative, token-bound evidence at capture.
 * The latch remains writable during the stop. IRQ wake and timer wake coalesce.
 */
bool zp_tx_publish(struct zp_tx_events *events, const zp_radio_event *event);
bool zp_tx_take(struct zp_tx_events *events, uint64_t token, uint64_t through_us,
                zp_radio_event *event);

/* Executor only. Fence first, then use the backend to stop/confirm quiet and
 * synchronize outstanding captures without destructive IRQ clear or reset.
 * Retire before clearing IRQ state or allowing a later trigger.
 */
bool zp_tx_fence(struct zp_tx_events *events, uint64_t token);
bool zp_tx_retire(struct zp_tx_events *events, uint64_t token, bool clock_changed,
                  uint64_t *observed_us, zp_radio_event *event);

/* The stop callback runs with the token fenced and publication still enabled.
 * It must synchronize any already captured evidence before returning. It may
 * report failure to confirm quiet. Destructive IRQ clear/reset belongs after
 * retirement, when no subsequent capture can be attributed to this token.
 */
typedef bool (*zp_tx_hardware_stop)(void *context, uint64_t token);
bool zp_tx_stop_and_resolve(struct zp_tx_events *events, uint64_t token, bool clock_changed,
                            uint64_t *observed_us, zp_radio_event *event,
                            zp_tx_hardware_stop stop, void *context);

#endif
