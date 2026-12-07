/* SPDX-License-Identifier: MIT */
#ifndef ZP_ZEPHYR_DIAGNOSTIC_H
#define ZP_ZEPHYR_DIAGNOSTIC_H

#include <stdbool.h>
#include "zephpacket/radio_diagnostic.h"

struct zp_diag_counters {
    uint32_t events[ZP_DIAG_KIND_COUNT];
    uint32_t lost; /* Ring full. Disabled ring does not count as a loss. */
};

void zp_diag_record(const struct zp_diag_record *record);
void zp_diag_note(enum zp_diag_kind kind, enum zp_diag_operation operation, uint64_t token,
                  uint64_t time_us, int32_t cause);
bool zp_diag_pop(struct zp_diag_record *record);
void zp_diag_snapshot(struct zp_diag_counters *counters);

#endif
