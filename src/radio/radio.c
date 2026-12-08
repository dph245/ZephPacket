/* SPDX-License-Identifier: MIT */
#include "zephpacket/radio.h"

#include <string.h>

enum { SLOT_FREE, SLOT_QUEUED, SLOT_ACTIVE, SLOT_RESULT };
enum { OP_IDLE = ZP_DIAG_IDLE, OP_CAD = ZP_DIAG_CAD, OP_TX = ZP_DIAG_TX };
enum {
    SLOT_COUNT = ZP_RADIO_PROTOCOLS * ZP_RADIO_SLOTS_PER_PROTOCOL,
    CONTROL_BURST = 2,
    BUDGET_BYPASSES = 2
};

static void diagnostic(const zp_radio *radio, const zp_radio_slot *slot,
                       enum zp_diag_kind kind, int32_t cause)
{
    if (!radio->diagnose)
        return;

    const bool active = slot && slot->state == SLOT_ACTIVE;
    const struct zp_diag_record record = {
        .time_us = radio->now_us,
        .id = slot ? slot->result.id : 0,
        .token = active ? radio->token : 0,
        .reserved_us = slot ? slot->result.reserved_us : 0,
        .charged_us = slot ? slot->result.charged_us : 0,
        .cause = cause,
        .kind = kind,
        .operation = active ? radio->operation : ZP_DIAG_IDLE,
    };
    radio->diagnose(&record);
}

static void budget_wait(const zp_radio *radio, zp_radio_slot *slot)
{
    if (!slot->budget_reported) {
        diagnostic(radio, slot, ZP_DIAG_DUTY_WAIT, 0);
        slot->budget_reported = true;
    }
}

static bool valid_profile(const zp_radio_config *config, zp_radio_profile profile)
{
    return profile.band < ZP_RADIO_BANDS &&
           profile.protocols < (1u << ZP_RADIO_PROTOCOLS) &&
           (!profile.protocols || config->bands[profile.band].limit_us);
}

static uint32_t bucket_width(zp_radio_band band)
{
    return 1u + (band.window_us - 1u) / (ZP_RADIO_AIRTIME_BUCKETS - 1u);
}

static uint32_t budget_left(const zp_radio *radio)
{
    const zp_radio_band band = radio->config.bands[radio->profile.band];
    if (!band.limit_us || radio->now_us - radio->quiet_since_us < band.window_us)
        return 0;

    const zp_radio_ledger *ledger = &radio->ledger[radio->profile.band];
    const uint32_t width = bucket_width(band);
    const uint64_t epoch = radio->now_us / width;
    const uint32_t keep = 1u + (band.window_us - 1u) / width;
    uint32_t used = 0;
    for (size_t i = 0; i < ZP_RADIO_AIRTIME_BUCKETS; ++i) {
        if (epoch - ledger->epoch[i] <= keep)
            used += ledger->charge_us[i];
    }
    return band.limit_us - used;
}

static void charge(zp_radio *radio, uint32_t duration)
{
    const zp_radio_band band = radio->config.bands[radio->profile.band];
    zp_radio_ledger *ledger = &radio->ledger[radio->profile.band];
    const uint64_t epoch = radio->now_us / bucket_width(band);
    const size_t index = epoch % ZP_RADIO_AIRTIME_BUCKETS;
    if (ledger->epoch[index] != epoch) {
        ledger->epoch[index] = epoch;
        ledger->charge_us[index] = 0;
    }
    ledger->charge_us[index] += duration;
}

static void finish(zp_radio *radio, zp_radio_slot *slot, zp_radio_outcome outcome, zp_radio_reason reason,
                   uint32_t charged, uint64_t end_us)
{
    slot->result.outcome = outcome;
    slot->result.reason = reason;
    slot->result.charged_us = charged;
    slot->result.end_us = end_us;
    if (reason == ZP_RADIO_DEADLINE)
        diagnostic(radio, slot, ZP_DIAG_DEADLINE, reason);
    diagnostic(radio, slot, outcome == ZP_RADIO_SENT ? ZP_DIAG_TX_DONE :
               outcome == ZP_RADIO_NOT_SENT ? ZP_DIAG_NOT_SENT : ZP_DIAG_UNKNOWN, reason);
    slot->state = SLOT_RESULT;
}

static void account_service(zp_radio *radio, uint32_t duration)
{
    if (!radio->contested)
        return;
    const zp_radio_slot *slot = &radio->slots[radio->active];
    const bool control = slot->request.priority == ZP_RADIO_CONTROL;
    const int64_t bound = radio->config.bands[radio->profile.band].limit_us;
    const int64_t cost = duration;
    int64_t balance = radio->balance[control] +
                      (slot->request.protocol == ZP_RADIO_MESHCORE ? cost : -cost);
    if (balance > bound)
        balance = bound;
    if (balance < -bound)
        balance = -bound;
    radio->balance[control] = balance;
}

static void finish_active(zp_radio *radio, zp_radio_outcome outcome, zp_radio_reason reason,
                          uint32_t charged, uint64_t end_us)
{
    zp_radio_slot *slot = &radio->slots[radio->active];
    account_service(radio, outcome == ZP_RADIO_SENT ? charged : slot->result.reserved_us);
    finish(radio, slot, outcome, reason, charged, end_us);
    radio->operation = OP_IDLE;
}

static void drop_queued(zp_radio *radio, zp_radio_reason reason)
{
    for (size_t i = 0; i < SLOT_COUNT; ++i) {
        if (radio->slots[i].state == SLOT_QUEUED)
            finish(radio, &radio->slots[i], ZP_RADIO_NOT_SENT, reason, 0, 0);
    }
}

static bool quiesce(zp_radio *radio, bool clock_valid)
{
    uint64_t confirmed_us;
    if (!radio->driver.quiesce(radio->context, &confirmed_us)) {
        diagnostic(radio, NULL, ZP_DIAG_LOCKED, ZP_RADIO_DRIVER_FAULT);
        return false;
    }
    if (clock_valid && confirmed_us > radio->now_us)
        radio->now_us = confirmed_us;
    diagnostic(radio, NULL, ZP_DIAG_QUIET, 0);
    return true;
}

static void finish_interrupted(zp_radio *radio, zp_radio_reason reason, bool clock_valid)
{
    const bool may_have_sent = radio->operation == OP_TX;
    const uint32_t reserved = may_have_sent ? radio->slots[radio->active].result.reserved_us : 0;
    if (reserved && clock_valid)
        charge(radio, reserved);
    finish_active(radio, may_have_sent ? ZP_RADIO_UNKNOWN : ZP_RADIO_NOT_SENT,
                  reason, reserved, 0);
}

static bool stop_tx(zp_radio *radio, zp_radio_reason reason, bool clock_changed);

static void stop_active(zp_radio *radio, zp_radio_reason reason, bool clock_valid)
{
    if (radio->operation == OP_CAD &&
        (reason == ZP_RADIO_CAD_TIMEOUT || reason == ZP_RADIO_CAD_FAILED))
        diagnostic(radio, &radio->slots[radio->active],
                   reason == ZP_RADIO_CAD_TIMEOUT ? ZP_DIAG_CAD_TIMEOUT : ZP_DIAG_CAD_ERROR, reason);
    if (radio->operation == OP_TX) {
        stop_tx(radio, reason, !clock_valid);
    } else {
        if (!quiesce(radio, clock_valid))
            radio->faulted = true;
        finish_interrupted(radio, reason, clock_valid);
    }
    if (radio->faulted)
        drop_queued(radio, ZP_RADIO_DRIVER_FAULT);
}

static void invalidate_end_times(zp_radio *radio)
{
    for (size_t i = 0; i < SLOT_COUNT; ++i) {
        if (radio->slots[i].state == SLOT_RESULT)
            radio->slots[i].result.end_us = 0;
    }
}

static bool advance(zp_radio *radio, uint64_t now_us)
{
    if (now_us < radio->now_us) {
        radio->now_us = now_us;
        if (radio->operation != OP_IDLE)
            stop_active(radio, ZP_RADIO_CLOCK_FAULT, false);
        invalidate_end_times(radio);
        radio->faulted = true;
        drop_queued(radio, ZP_RADIO_CLOCK_FAULT);
        return false;
    }
    if (radio->faulted)
        return false;
    radio->now_us = now_us;
    return true;
}

bool zp_radio_init(zp_radio *radio, zp_radio_driver driver, void *context,
                   zp_radio_config config, zp_radio_profile profile, uint64_t now_us)
{
    if (!radio || !driver.claim || !driver.quiesce || !driver.configure || !driver.rx_busy ||
        !driver.reserve_us || !driver.begin_cad || !driver.begin_tx || !driver.take_tx_event ||
        !driver.stop_and_resolve ||
        !config.cad_timeout_us || !config.cad_backoff_us || !valid_profile(&config, profile) ||
        driver.min_cad_us > config.cad_timeout_us ||
        (driver.max_cad_us && driver.max_cad_us < driver.min_cad_us))
        return false;
    for (size_t i = 0; i < ZP_RADIO_BANDS; ++i) {
        if (config.bands[i].limit_us > config.bands[i].window_us)
            return false;
    }
    if (!driver.claim(context))
        return false;

    memset(radio, 0, sizeof(*radio));
    radio->driver = driver;
    radio->context = context;
    radio->config = config;
    radio->profile = profile;
    zp_radio_reset(radio, now_us);
    return true;
}

void zp_radio_set_diagnostics(zp_radio *radio, zp_diag_observer observer)
{
    radio->diagnose = observer;
}

bool zp_radio_faulted(const zp_radio *radio)
{
    return radio->faulted;
}

zp_radio_submit_status zp_radio_submit(zp_radio *radio, zp_radio_request request,
                                       const uint8_t *frame, size_t length, uint64_t *id)
{
    if (!id || !frame || !length || length > ZP_RADIO_MAX_FRAME ||
        (unsigned)request.protocol >= ZP_RADIO_PROTOCOLS ||
        (unsigned)request.priority > ZP_RADIO_ADMIN ||
        (request.deadline_us && (request.deadline_us <= request.earliest_us ||
                                 request.deadline_us <= radio->now_us)))
        return ZP_RADIO_INVALID;
    if (radio->faulted || radio->next_id == UINT64_MAX || radio->token == UINT64_MAX)
        return ZP_RADIO_OFFLINE;
    if (!(radio->profile.protocols & (1u << request.protocol)))
        return ZP_RADIO_DISABLED;

    const size_t first = (size_t)request.protocol * ZP_RADIO_SLOTS_PER_PROTOCOL;
    const bool control = request.priority == ZP_RADIO_CONTROL;
    const size_t count = ZP_RADIO_SLOTS_PER_PROTOCOL - (control ? 0u : ZP_RADIO_CONTROL_RESERVE);
    for (size_t i = 0; i < count; ++i) {
        const size_t index = control ? ZP_RADIO_SLOTS_PER_PROTOCOL - 1u - i : i;
        zp_radio_slot *slot = &radio->slots[first + index];
        if (slot->state != SLOT_FREE)
            continue;
        const uint32_t cost = radio->driver.reserve_us(radio->context, length);
        if (!cost || cost > radio->config.bands[radio->profile.band].limit_us)
            return ZP_RADIO_IMPOSSIBLE;
        slot->request = request;
        slot->result = (zp_radio_result){.id = ++radio->next_id, .tag = request.tag,
                                        .owner = request.owner, .profile_id = radio->profile.id,
                                        .reserved_us = cost, .protocol = request.protocol};
        memcpy(slot->frame, frame, length);
        slot->length = (uint8_t)length;
        slot->bypasses = 0;
        slot->backing_off = false;
        slot->budget_reported = false;
        slot->state = SLOT_QUEUED;
        diagnostic(radio, slot, ZP_DIAG_QUEUED, 0);
        *id = slot->result.id;
        return ZP_RADIO_ACCEPTED;
    }
    return ZP_RADIO_FULL;
}

static bool expired(const zp_radio *radio, const zp_radio_slot *slot)
{
    return slot->request.deadline_us && radio->now_us >= slot->request.deadline_us;
}

static bool start_before_deadline(const zp_radio *radio, const zp_radio_slot *slot, uint32_t cad_us)
{
    const uint64_t deadline = slot->request.deadline_us;
    const uint64_t lead = (uint64_t)cad_us + radio->driver.max_tx_start_latency_us;
    return !deadline || (deadline > radio->now_us &&
                         deadline - radio->now_us > lead);
}

static void defer(zp_radio *radio)
{
    zp_radio_slot *slot = &radio->slots[radio->active];
    account_service(radio, slot->result.reserved_us);
    slot->retry_since_us = radio->now_us;
    slot->backing_off = true;
    slot->state = SLOT_QUEUED;
    radio->operation = OP_IDLE;
}

static uint64_t tx_duration_bound(const zp_radio *radio)
{
    return (uint64_t)radio->driver.max_tx_start_latency_us +
           radio->slots[radio->active].result.reserved_us;
}

static uint64_t irq_wait(const zp_radio *radio)
{
    return tx_duration_bound(radio) + radio->config.tx_irq_slack_us;
}

static void begin_tx(zp_radio *radio)
{
    zp_radio_slot *slot = &radio->slots[radio->active];
    if (!start_before_deadline(radio, slot, 0)) {
        finish_active(radio, ZP_RADIO_NOT_SENT, ZP_RADIO_DEADLINE, 0, 0);
        return;
    }
    if (UINT64_MAX - radio->now_us <= irq_wait(radio)) {
        finish_active(radio, ZP_RADIO_NOT_SENT, ZP_RADIO_CLOCK_FAULT, 0, 0);
        return;
    }
    uint32_t cost = slot->result.reserved_us;
    const bool budget_blocked = cost > budget_left(radio);
    if (radio->driver.rx_busy(radio->context) || budget_blocked) {
        if (budget_blocked)
            budget_wait(radio, slot);
        defer(radio);
        return;
    }

    /* The sole TX entry point. The active slot holds the full reservation.
     * No later admission can run until this operation settles it.
     */
    radio->operation = OP_TX;
    radio->operation_since_us = radio->now_us;
    diagnostic(radio, slot, ZP_DIAG_TX_HANDOFF, 0);
    const zp_radio_start status = radio->driver.begin_tx(radio->context, radio->token,
                                                         slot->frame, slot->length, cost,
                                                         radio->now_us,
                                                         slot->request.deadline_us);
    if (status == ZP_RADIO_START_NO_RF)
        finish_active(radio, ZP_RADIO_NOT_SENT, ZP_RADIO_TX_FAILED, 0, 0);
    else if (status == ZP_RADIO_START_DEADLINE)
        finish_active(radio, ZP_RADIO_NOT_SENT, ZP_RADIO_DEADLINE, 0, 0);
    else if (status != ZP_RADIO_STARTED)
        stop_active(radio, ZP_RADIO_TX_FAILED, true);
}

static bool valid_tx_done(const zp_radio *radio, const zp_radio_event *event)
{
    const zp_radio_slot *slot = &radio->slots[radio->active];
    const uint64_t dispatch = radio->operation_since_us;
    return event->latest_start_us >= dispatch &&
           event->latest_start_us - dispatch <= radio->driver.max_tx_start_latency_us &&
           (!slot->request.deadline_us || event->latest_start_us < slot->request.deadline_us) &&
           event->end_us <= event->captured_us && event->end_us > dispatch &&
           event->end_us - dispatch <= tx_duration_bound(radio) &&
           (event->end_us <= event->latest_start_us ||
            event->end_us - event->latest_start_us <= slot->result.reserved_us) &&
           event->airtime_us <= slot->result.reserved_us &&
           event->end_us - dispatch >= event->airtime_us &&
           (!event->airtime_us || event->end_us - event->airtime_us <= event->latest_start_us);
}

/* A terminal record can settle the slot or require quiescence. Leave the slot
 * active in the latter case so every forced stop uses the same accounting.
 */
static bool resolve_tx_event(zp_radio *radio, const zp_radio_event *event, uint64_t through_us,
                             zp_radio_reason *reason)
{
    if (event->token != radio->token)
        return false;
    zp_radio_slot *slot = &radio->slots[radio->active];
    const bool chip_done = event->kind == ZP_RADIO_TX_CHIP_DONE;
    if (event->captured_us < radio->operation_since_us || event->captured_us > through_us ||
        event->kind < ZP_RADIO_TX_DONE || event->kind > ZP_RADIO_TX_UNCERTAIN ||
        (chip_done && (!radio->driver.allow_chip_done || slot->request.deadline_us ||
                       event->end_us || event->latest_start_us || event->airtime_us)) ||
        (event->kind == ZP_RADIO_TX_DONE && !valid_tx_done(radio, event))) {
        radio->faulted = true;
        *reason = ZP_RADIO_DRIVER_FAULT;
        return true;
    }
    if (event->captured_us - radio->operation_since_us > irq_wait(radio))
        return false;

    if (event->kind == ZP_RADIO_TX_DONE || chip_done) {
        const uint32_t cost = event->airtime_us ? event->airtime_us : slot->result.reserved_us;
        slot->result.measured_us = event->airtime_us;
        charge(radio, cost);
        finish_active(radio, ZP_RADIO_SENT, ZP_RADIO_COMPLETED, cost, event->end_us);
    } else if (event->kind == ZP_RADIO_TX_NO_RF || event->kind == ZP_RADIO_TX_DEADLINE) {
        finish_active(radio, ZP_RADIO_NOT_SENT,
                      event->kind == ZP_RADIO_TX_DEADLINE ? ZP_RADIO_DEADLINE : ZP_RADIO_TX_FAILED, 0, 0);
    } else {
        *reason = ZP_RADIO_TX_FAILED;
        return true;
    }
    return false;
}

static bool stop_tx(zp_radio *radio, zp_radio_reason reason, bool clock_changed)
{
    zp_radio_event event = {0};
    uint64_t observed_us = radio->now_us;
    const bool quiet = radio->driver.stop_and_resolve(radio->context, radio->token,
                                                      clock_changed, &observed_us, &event);
    if (observed_us > radio->now_us)
        radio->now_us = observed_us;
    if (!clock_changed)
        resolve_tx_event(radio, &event, observed_us, &reason);
    if (radio->operation == OP_TX)
        finish_interrupted(radio, reason, !clock_changed);
    diagnostic(radio, NULL, quiet ? ZP_DIAG_QUIET : ZP_DIAG_LOCKED,
               quiet ? 0 : ZP_RADIO_DRIVER_FAULT);
    if (!quiet)
        radio->faulted = true;
    return quiet;
}

static void service_tx(zp_radio *radio, bool interrupt, zp_radio_reason reason)
{
    if (interrupt) {
        stop_active(radio, reason, true);
        return;
    }
    zp_radio_event event;
    if (radio->driver.take_tx_event(radio->context, radio->token, radio->now_us, &event) &&
        resolve_tx_event(radio, &event, radio->now_us, &reason))
        stop_active(radio, reason, true);
}

static void handle_cad_event(zp_radio *radio, const zp_radio_event *event)
{
    if (!event || event->token != radio->token ||
        radio->now_us - radio->operation_since_us > radio->config.cad_timeout_us)
        return;
    zp_radio_slot *slot = &radio->slots[radio->active];
    if (event->kind == ZP_RADIO_CAD_CLEAR) {
        diagnostic(radio, slot, ZP_DIAG_CAD_CLEAR, 0);
        begin_tx(radio);
    } else if (event->kind == ZP_RADIO_CAD_BUSY) {
        diagnostic(radio, slot, ZP_DIAG_CAD_BUSY, 0);
        defer(radio);
    } else if (event->kind == ZP_RADIO_CAD_ERROR) {
        stop_active(radio, ZP_RADIO_CAD_FAILED, true);
    }
}

static void expire(zp_radio *radio)
{
    if (radio->operation == OP_CAD) {
        if (expired(radio, &radio->slots[radio->active]))
            stop_active(radio, ZP_RADIO_DEADLINE, true);
        else if (radio->now_us - radio->operation_since_us >= radio->config.cad_timeout_us)
            stop_active(radio, ZP_RADIO_CAD_TIMEOUT, true);
    }
    for (size_t i = 0; i < SLOT_COUNT; ++i) {
        zp_radio_slot *slot = &radio->slots[i];
        if (slot->state == SLOT_QUEUED && expired(radio, slot))
            finish(radio, slot, ZP_RADIO_NOT_SENT, ZP_RADIO_DEADLINE, 0, 0);
    }
}

static bool ready(const zp_radio *radio, const zp_radio_slot *slot)
{
    return slot->state == SLOT_QUEUED && radio->now_us >= slot->request.earliest_us &&
           (!slot->backing_off ||
            radio->now_us - slot->retry_since_us >= radio->config.cad_backoff_us);
}

typedef struct {
    uint8_t oldest[2][ZP_RADIO_PROTOCOLS];
} candidates;

static uint8_t pick(const zp_radio *radio, const candidates *set, bool *control)
{
    const bool has_data = set->oldest[0][0] != SLOT_COUNT || set->oldest[0][1] != SLOT_COUNT;
    const bool has_control = set->oldest[1][0] != SLOT_COUNT || set->oldest[1][1] != SLOT_COUNT;
    *control = has_control && (!has_data || radio->control_streak < CONTROL_BURST);
    const uint8_t mesh = set->oldest[*control][ZP_RADIO_MESHCORE];
    const uint8_t ax = set->oldest[*control][ZP_RADIO_AX25];
    if (mesh == SLOT_COUNT || ax == SLOT_COUNT)
        return mesh != SLOT_COUNT ? mesh : ax;
    const int64_t balance = radio->balance[*control];
    return balance < 0 || (!balance && radio->slots[mesh].result.id < radio->slots[ax].result.id)
           ? mesh : ax;
}

static void add_candidate(const zp_radio *radio, candidates *set, uint8_t index)
{
    const zp_radio_slot *slot = &radio->slots[index];
    uint8_t *oldest = &set->oldest[slot->request.priority == ZP_RADIO_CONTROL][slot->request.protocol];
    if (*oldest == SLOT_COUNT || slot->result.id < radio->slots[*oldest].result.id)
        *oldest = index;
}

static uint8_t deadline_control(const zp_radio *radio, uint32_t available)
{
    const uint32_t cad_us = radio->driver.max_cad_us ?
                            radio->driver.max_cad_us : radio->driver.min_cad_us;
    uint8_t selected = SLOT_COUNT;
    for (uint8_t i = 0; i < SLOT_COUNT; ++i) {
        const zp_radio_slot *slot = &radio->slots[i];
        if (slot->request.priority != ZP_RADIO_CONTROL || !slot->request.deadline_us ||
            slot->result.reserved_us > available || !ready(radio, slot) ||
            !start_before_deadline(radio, slot, cad_us))
            continue;
        if (selected == SLOT_COUNT ||
            slot->request.deadline_us < radio->slots[selected].request.deadline_us ||
            (slot->request.deadline_us == radio->slots[selected].request.deadline_us &&
             slot->result.id < radio->slots[selected].result.id))
            selected = i;
    }
    return selected;
}

static void schedule(zp_radio *radio)
{
    const uint32_t available = budget_left(radio);
    if (radio->diagnose) {
        for (size_t i = 0; i < SLOT_COUNT; ++i) {
            zp_radio_slot *slot = &radio->slots[i];
            if (ready(radio, slot) && slot->result.reserved_us > available)
                budget_wait(radio, slot);
        }
    }
    if (!available || radio->driver.rx_busy(radio->context))
        return;

    candidates all = {{{SLOT_COUNT, SLOT_COUNT}, {SLOT_COUNT, SLOT_COUNT}}};
    candidates fitting = all;
    for (uint8_t i = 0; i < SLOT_COUNT; ++i) {
        const zp_radio_slot *slot = &radio->slots[i];
        if (ready(radio, slot) && start_before_deadline(radio, slot, radio->driver.min_cad_us)) {
            add_candidate(radio, &all, i);
            if (slot->result.reserved_us <= available)
                add_candidate(radio, &fitting, i);
        }
    }
    bool control;
    uint8_t index = pick(radio, &all, &control);
    if (index == SLOT_COUNT)
        return;
    zp_radio_slot *preferred = &radio->slots[index];
    if (preferred->result.reserved_us > available) {
        if (preferred->bypasses < BUDGET_BYPASSES) {
            index = pick(radio, &fitting, &control);
        } else if (!control && preferred->bypasses == BUDGET_BYPASSES) {
            /* Spend at most one extra CAD attempt per budget-blocked data
             * job, only for a fitting control frame with a feasible deadline.
             */
            index = deadline_control(radio, available);
            control = true;
        } else {
            return;
        }
        if (index == SLOT_COUNT)
            return;
        ++preferred->bypasses;
    }
    if (radio->token == UINT64_MAX) {
        radio->faulted = true;
        drop_queued(radio, ZP_RADIO_DRIVER_FAULT);
        return;
    }

    zp_radio_slot *slot = &radio->slots[index];
    /* A failed access attempt also consumes a scheduling turn. This cost
     * affects arbitration only. The ledger records RF airtime separately.
     */
    const uint8_t peer = (uint8_t)(1u - (unsigned)slot->request.protocol);
    radio->contested = all.oldest[control][peer] != SLOT_COUNT;
    if (!control)
        radio->control_streak = 0;
    else if (radio->control_streak < CONTROL_BURST)
        ++radio->control_streak;

    radio->active = index;
    radio->operation = OP_CAD;
    radio->operation_since_us = radio->now_us;
    slot->state = SLOT_ACTIVE;
    slot->budget_reported = false;
    ++radio->token;
    diagnostic(radio, slot, ZP_DIAG_CAD_START, 0);
    if (!radio->driver.begin_cad(radio->context, radio->token))
        stop_active(radio, ZP_RADIO_CAD_FAILED, true);
}

void zp_radio_step(zp_radio *radio, uint64_t now_us, const zp_radio_event *event)
{
    if (!advance(radio, now_us))
        return;
    const bool was_idle = radio->operation == OP_IDLE;
    if (radio->operation == OP_TX)
        service_tx(radio, now_us - radio->operation_since_us > irq_wait(radio), ZP_RADIO_TX_TIMEOUT);
    else if (radio->operation == OP_CAD)
        handle_cad_event(radio, event);
    expire(radio);
    if (!radio->faulted && was_idle)
        schedule(radio);
}

void zp_radio_disconnect(zp_radio *radio, uint64_t now_us, uint32_t owner)
{
    if (!advance(radio, now_us))
        return;
    if (radio->operation == OP_TX)
        service_tx(radio, radio->slots[radio->active].request.owner == owner, ZP_RADIO_DISCONNECTED);
    for (size_t i = 0; i < SLOT_COUNT; ++i) {
        zp_radio_slot *slot = &radio->slots[i];
        if (slot->request.owner == owner && slot->state == SLOT_QUEUED)
            finish(radio, slot, ZP_RADIO_NOT_SENT, ZP_RADIO_DISCONNECTED, 0, 0);
    }
    if (radio->operation == OP_CAD && radio->slots[radio->active].request.owner == owner)
        stop_active(radio, ZP_RADIO_DISCONNECTED, true);
}

bool zp_radio_set_profile(zp_radio *radio, uint64_t now_us, zp_radio_profile profile)
{
    if (!advance(radio, now_us) || radio->operation != OP_IDLE ||
        !valid_profile(&radio->config, profile) || radio->driver.rx_busy(radio->context))
        return false;
    if (radio->profile.id == profile.id && radio->profile.band == profile.band &&
        radio->profile.protocols == profile.protocols)
        return true;
    if (!radio->driver.configure(radio->context, profile)) {
        diagnostic(radio, NULL, ZP_DIAG_LOCKED, ZP_RADIO_DRIVER_FAULT);
        radio->faulted = true;
        drop_queued(radio, ZP_RADIO_DRIVER_FAULT);
        return false;
    }
    drop_queued(radio, ZP_RADIO_PROFILE_CHANGED);
    radio->balance[0] = 0;
    radio->balance[1] = 0;
    radio->control_streak = 0;
    radio->profile = profile;
    return true;
}

static bool reset(zp_radio *radio, uint64_t now_us, bool clock_changed)
{
    radio->now_us = now_us;
    if (clock_changed)
        invalidate_end_times(radio);

    drop_queued(radio, ZP_RADIO_RESET);
    const bool quiet = radio->operation == OP_TX ? stop_tx(radio, ZP_RADIO_RESET, clock_changed)
                                                : quiesce(radio, true);
    if (radio->operation != OP_IDLE)
        finish_interrupted(radio, ZP_RADIO_RESET, !clock_changed);
    radio->faulted = !quiet || !radio->driver.configure(radio->context, radio->profile);
    diagnostic(radio, NULL, radio->faulted ? ZP_DIAG_LOCKED : ZP_DIAG_RECOVERY,
               radio->faulted ? ZP_RADIO_DRIVER_FAULT : 0);
    if (radio->faulted)
        return false;

    memset(radio->ledger, 0, sizeof(radio->ledger));
    radio->balance[0] = 0;
    radio->balance[1] = 0;
    radio->control_streak = 0;
    radio->quiet_since_us = radio->now_us;
    return true;
}

bool zp_radio_reset(zp_radio *radio, uint64_t now_us)
{
    return reset(radio, now_us, now_us < radio->now_us);
}

bool zp_radio_reset_new_clock(zp_radio *radio, uint64_t now_us)
{
    return reset(radio, now_us, true);
}

bool zp_radio_take_result(zp_radio *radio, zp_radio_result *result)
{
    if (!result)
        return false;
    for (size_t i = 0; i < SLOT_COUNT; ++i) {
        zp_radio_slot *slot = &radio->slots[i];
        if (slot->state == SLOT_RESULT) {
            *result = slot->result;
            slot->state = SLOT_FREE;
            return true;
        }
    }
    return false;
}
