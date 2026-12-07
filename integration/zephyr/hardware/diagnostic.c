/* SPDX-License-Identifier: MIT */
#include "diagnostic.h"

#include <zephyr/kernel.h>

static struct k_spinlock lock;
static struct zp_diag_counters totals;

#if ZP_DIAG_RING
#define ZP_DIAG_CAPACITY 16
static struct zp_diag_record ring[ZP_DIAG_CAPACITY];
static unsigned head, count;
#endif

void zp_diag_record(const struct zp_diag_record *record)
{
    if (record->kind >= ZP_DIAG_KIND_COUNT)
        return;

    k_spinlock_key_t key = k_spin_lock(&lock);
    if (totals.events[record->kind] < UINT32_MAX)
        ++totals.events[record->kind];
#if ZP_DIAG_RING
    if (count < ZP_DIAG_CAPACITY) {
        ring[(head + count) % ZP_DIAG_CAPACITY] = *record;
        ++count;
    } else if (totals.lost < UINT32_MAX) {
        ++totals.lost;
    }
#endif
    k_spin_unlock(&lock, key);
}

void zp_diag_note(enum zp_diag_kind kind, enum zp_diag_operation operation, uint64_t token,
                  uint64_t time_us, int32_t cause)
{
    const struct zp_diag_record record = {
        .time_us = time_us, .kind = kind, .operation = operation, .token = token,
        .cause = cause,
    };
    zp_diag_record(&record);
}

__attribute__((used, retain)) bool zp_diag_pop(struct zp_diag_record *record)
{
#if ZP_DIAG_RING
    k_spinlock_key_t key = k_spin_lock(&lock);
    const bool present = count != 0;
    if (present) {
        *record = ring[head];
        head = (head + 1) % ZP_DIAG_CAPACITY;
        --count;
    }
    k_spin_unlock(&lock, key);
    return present;
#else
    ARG_UNUSED(record);
    return false;
#endif
}

__attribute__((used, retain)) void zp_diag_snapshot(struct zp_diag_counters *counters)
{
    k_spinlock_key_t key = k_spin_lock(&lock);
    *counters = totals;
    k_spin_unlock(&lock, key);
}
