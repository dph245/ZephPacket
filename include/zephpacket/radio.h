/* SPDX-License-Identifier: MIT */
#ifndef ZEPHPACKET_RADIO_H
#define ZEPHPACKET_RADIO_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "zephpacket/radio_diagnostic.h"

enum {
    ZP_RADIO_PROTOCOLS = 2,
    ZP_RADIO_BANDS = 2,
    ZP_RADIO_SLOTS_PER_PROTOCOL = 4,
    ZP_RADIO_CONTROL_RESERVE = 1,
    ZP_RADIO_MAX_FRAME = 255,
    ZP_RADIO_AIRTIME_BUCKETS = 64
};

typedef enum { ZP_RADIO_MESHCORE, ZP_RADIO_AX25 } zp_radio_protocol;
typedef enum { ZP_RADIO_DATA, ZP_RADIO_CONTROL, ZP_RADIO_ADMIN } zp_radio_class;

typedef struct {
    uint32_t id;
    uint8_t band;
    uint8_t protocols; /* Bitmask indexed by zp_radio_protocol, zero disables TX. */
} zp_radio_profile;

typedef struct {
    uint32_t window_us;
    uint32_t limit_us;
} zp_radio_band;

typedef struct {
    zp_radio_band bands[ZP_RADIO_BANDS];
    uint32_t cad_timeout_us;
    uint32_t cad_backoff_us;
    uint32_t tx_irq_slack_us; /* Maximum additional time for IRQ capture. */
} zp_radio_config;

typedef enum {
    ZP_RADIO_STARTED,
    ZP_RADIO_START_NO_RF,
    ZP_RADIO_START_DEADLINE,
    ZP_RADIO_START_UNCERTAIN
} zp_radio_start;

typedef struct zp_radio_event zp_radio_event;

typedef struct {
    /* Exclusive lifetime claim for this chip, enforced by the adapter. */
    bool (*claim)(void *context);
    /* For idle/CAD or recovery without an active TX token. Success proves the
     * radio is idle and no pending command can radiate. Report the confirmation
     * time in the executor's time domain.
     */
    bool (*quiesce)(void *context, uint64_t *confirmed_us);
    bool (*configure)(void *context, zp_radio_profile profile); /* No RF even on failure. */
    bool (*rx_busy)(void *context); /* Includes RX re-arm and a driver that is not ready. */
    /* Pure estimate of an upper bound on modulation for this profile and length. */
    uint32_t (*reserve_us)(void *context, size_t length);
    bool (*begin_cad)(void *context, uint64_t token);
    /* Bounds from CAD dispatch to processing CAD_CLEAR by the executor,
     * valid for all supported profiles. Zero minimum is a trivial bound.
     * Zero maximum means no upper bound is available.
     */
    uint32_t min_cad_us;
    uint32_t max_cad_us;
    /* Bound from the executor's TX dispatch timestamp to physical RF start,
     * including handoff, bus and chip latency. Zero means no elapsed tick.
     * The deadline is absolute and exclusive, zero means none. At the final
     * trigger the adapter must account for its remaining worst-case latency.
     * Report DEADLINE only when this token cannot have generated RF and no
     * pending command can still do so. Apply the same rule to deferred starts.
     */
    uint32_t max_tx_start_latency_us;
    zp_radio_start (*begin_tx)(void *context, uint64_t token,
                               const uint8_t *frame, size_t length, uint32_t reserve_us,
                               uint64_t dispatch_us, uint64_t deadline_us);
    /* Nonblocking, synchronized take of a terminal TX record for this token.
     * Publish at IRQ capture, ahead of any deferred notification. When polled
     * after the capture cutoff, a record captured by that cutoff must already
     * be visible. The cutoff is inclusive: dispatch + max_tx_start_latency_us
     * + reserve_us + tx_irq_slack_us. While TX is pending, guarantee an executor
     * wake strictly after that cutoff (at least cutoff + 1 in this clock),
     * even if a timer ran at the cutoff and no IRQ notification arrives.
     * Leave captures newer than through_us pending. Discard old tokens without
     * hiding the current record.
     */
    bool (*take_tx_event)(void *context, uint64_t token, uint64_t through_us, zp_radio_event *event);
    /* Fence new triggers for the token, preserve capture through the stop, and
     * retire the token against concurrent capture in one bounded transaction.
     * Return true only if the radio is quiet and no command can still radiate.
     * On either return write observed_us in the current executor clock at
     * closure (at or after quiet confirmation on success).
     * For the same clock, return any terminal evidence already captured for
     * the token or captured through closure, including while stopping. Keep
     * the original physical end and IRQ capture times. Leave event untouched
     * if there is no record. Merge captures racing with retirement before any
     * destructive clear or reset, even on failure. An uncertain indication
     * cannot overwrite definitive evidence. Captures after retirement cannot
     * publish for the retired token or affect a new one.
     * With clock_changed, discard old captures without comparing their times.
     */
    bool (*stop_and_resolve)(void *context, uint64_t token, bool clock_changed,
                             uint64_t *observed_us, zp_radio_event *event);
    /* A functional lab adapter may report chip completion without RF timing.
     * Such jobs must have no exclusive start deadline and are charged in full. */
    bool allow_chip_done;
} zp_radio_driver;

typedef enum {
    ZP_RADIO_CAD_CLEAR,
    ZP_RADIO_CAD_BUSY,
    ZP_RADIO_CAD_ERROR,
    ZP_RADIO_TX_DONE,
    ZP_RADIO_TX_NO_RF, /* Positive proof of no past or future RF for this token. */
    ZP_RADIO_TX_DEADLINE,
    ZP_RADIO_TX_CHIP_DONE, /* Token-bound chip completion, no physical T1 timestamp. */
    ZP_RADIO_TX_UNCERTAIN
} zp_radio_event_kind;

struct zp_radio_event {
    zp_radio_event_kind kind;
    uint64_t token;
    uint64_t end_us; /* Driver-observed RF end, only for TX_DONE. */
    uint32_t airtime_us; /* For TX_DONE, zero when modulation duration was not measured. */
    uint64_t captured_us; /* TX only, IRQ capture on the executor's monotonic clock. */
    uint64_t latest_start_us; /* TX_DONE only, actual RF start or a proven upper bound. */
};

typedef struct {
    zp_radio_protocol protocol;
    zp_radio_class priority;
    uint32_t owner;
    uint64_t tag;
    uint64_t earliest_us;
    uint64_t deadline_us; /* Exclusive TX-start deadline, zero means none. */
} zp_radio_request;

typedef enum {
    ZP_RADIO_ACCEPTED,
    ZP_RADIO_INVALID,
    ZP_RADIO_DISABLED,
    ZP_RADIO_FULL,
    ZP_RADIO_IMPOSSIBLE,
    ZP_RADIO_OFFLINE
} zp_radio_submit_status;

typedef enum { ZP_RADIO_SENT, ZP_RADIO_NOT_SENT, ZP_RADIO_UNKNOWN } zp_radio_outcome;
typedef enum {
    ZP_RADIO_COMPLETED,
    ZP_RADIO_DEADLINE,
    ZP_RADIO_DISCONNECTED,
    ZP_RADIO_PROFILE_CHANGED,
    ZP_RADIO_RESET,
    ZP_RADIO_CLOCK_FAULT,
    ZP_RADIO_CAD_FAILED,
    ZP_RADIO_CAD_TIMEOUT,
    ZP_RADIO_TX_FAILED,
    ZP_RADIO_TX_TIMEOUT,
    ZP_RADIO_DRIVER_FAULT
} zp_radio_reason;

typedef struct {
    uint64_t id;
    uint64_t tag;
    uint64_t end_us; /* Nonzero for SENT with a usable timestamp in the current clock domain. */
    uint32_t owner;
    uint32_t profile_id;
    uint32_t reserved_us;
    uint32_t charged_us;
    uint32_t measured_us;
    zp_radio_protocol protocol;
    zp_radio_outcome outcome;
    zp_radio_reason reason;
} zp_radio_result;

/* Static storage. Callers must not edit fields, copy, or move an initialized manager. */
typedef struct {
    zp_radio_request request;
    zp_radio_result result;
    uint64_t retry_since_us;
    uint8_t frame[ZP_RADIO_MAX_FRAME];
    uint8_t length;
    uint8_t state;
    uint8_t bypasses;
    bool backing_off;
    bool budget_reported;
} zp_radio_slot;

typedef struct {
    uint64_t epoch[ZP_RADIO_AIRTIME_BUCKETS];
    uint32_t charge_us[ZP_RADIO_AIRTIME_BUCKETS];
} zp_radio_ledger;

typedef struct {
    zp_radio_driver driver;
    void *context;
    zp_radio_config config;
    zp_diag_observer diagnose;
    zp_radio_profile profile;
    zp_radio_slot slots[ZP_RADIO_PROTOCOLS * ZP_RADIO_SLOTS_PER_PROTOCOL];
    zp_radio_ledger ledger[ZP_RADIO_BANDS];
    int64_t balance[2];
    uint64_t now_us;
    uint64_t quiet_since_us;
    uint64_t next_id;
    uint64_t token;
    uint64_t operation_since_us;
    uint8_t active;
    uint8_t operation;
    uint8_t control_streak;
    bool contested;
    bool faulted;
} zp_radio;

/* Call from a single executor. Sample now_us anew before each timed call.
 * The driver reports events to the executor without reentry.
 * TX_DONE, TX_CHIP_DONE, TX_NO_RF, TX_DEADLINE, CAD_CLEAR and CAD_BUSY end their
 * corresponding driver operation. A terminal TX verdict and START_NO_RF/DEADLINE
 * prove no more RF can follow for that token, including when a callback is late.
 * The driver must enforce the reserved upper bound even without a completion.
 * init requires unused storage. On false no claim was taken. On true, check
 * fault status. Initialization always starts with conservative restart admission.
 */
bool zp_radio_init(zp_radio *radio, zp_radio_driver driver, void *context,
                   zp_radio_config config, zp_radio_profile profile, uint64_t now_us);
bool zp_radio_faulted(const zp_radio *radio);
/* Install or remove an observer from the same serialized executor as step. */
void zp_radio_set_diagnostics(zp_radio *radio, zp_diag_observer observer);
/* Uses the time last supplied to the executor. The accepted bytes are copied. */
zp_radio_submit_status zp_radio_submit(zp_radio *radio, zp_radio_request request,
                                       const uint8_t *frame, size_t length, uint64_t *id);
/* The event argument carries CAD only. TX timeout uses stop_and_resolve.
 * Pump on notifications, deadlines, timeouts, backoff or budget. Drain results
 * before pumping again to select work.
 */
void zp_radio_step(zp_radio *radio, uint64_t now_us, const zp_radio_event *event);
void zp_radio_disconnect(zp_radio *radio, uint64_t now_us, uint32_t owner);
/* Reconfigure only with an idle radio. Both band ledgers retain their history. */
bool zp_radio_set_profile(zp_radio *radio, uint64_t now_us, zp_radio_profile profile);
/* Stop and resolve active TX together, then restart the full observation-window
 * guard after confirmed quiet. A backward now_us denotes a clock change.
 * Outstanding results remain available. Driver tokens and request IDs are preserved.
 */
bool zp_radio_reset(zp_radio *radio, uint64_t now_us);
/* Explicit clock change, including when now_us is numerically nondecreasing.
 * Do not compare old TX records with the new clock. Pending results retain
 * their outcome but lose old end timestamps. Consumers must also invalidate
 * previously taken timestamps on clock change or clock fault.
 */
bool zp_radio_reset_new_clock(zp_radio *radio, uint64_t now_us);
/* The executor must drain independently of host delivery. A pending result counts
 * against the pool until taken, and a disconnected host need not receive it.
 */
bool zp_radio_take_result(zp_radio *radio, zp_radio_result *result);

#endif
