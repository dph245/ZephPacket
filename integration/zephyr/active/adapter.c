/* SPDX-License-Identifier: MIT */
#include "adapter.h"
#include "cad_timing.h"

BUILD_ASSERT(IS_ENABLED(CONFIG_ARCH_POSIX));

static bool owns(const struct zp_sim_adapter *adapter)
{
    return !k_is_in_isr() && adapter->executor == k_current_get() &&
           atomic_ptr_get(&adapter->chip->owner) == adapter;
}

static bool claim(void *context)
{
    struct zp_sim_adapter *adapter = context;
    if (k_is_in_isr() || !atomic_ptr_cas(&adapter->chip->owner, NULL, adapter)) {
        return false;
    }
    adapter->executor = k_current_get();
    return true;
}

static bool snapshot(struct zp_sim_adapter *adapter, bool close, struct zp_sim_edge *edge)
{
    k_spinlock_key_t key = k_spin_lock(&adapter->capture_lock);
    const bool valid = adapter->edge_valid;
    if (valid) {
        *edge = adapter->edge;
    }
    if (close) {
        adapter->capture_open = false;
    }
    k_spin_unlock(&adapter->capture_lock, key);
    return valid;
}

static void retire(struct zp_sim_adapter *adapter, bool clock_changed,
                   uint64_t *observed, zp_radio_event *event)
{
    zp_tx_retire(&adapter->events, adapter->token, clock_changed, observed, event);
    adapter->token = 0;
}

static bool prepare(struct zp_sim_adapter *adapter)
{
    return zp_chip_clear(adapter->chip) && adapter->chip->dio_low(adapter->chip->context);
}

static bool prepare_operation(struct zp_sim_adapter *adapter, enum zp_chip_operation operation)
{
    return prepare(adapter) && zp_chip_route_dio(adapter->chip, operation) &&
           adapter->chip->dio_low(adapter->chip->context);
}

static bool arm(struct zp_sim_adapter *adapter, uint64_t token, uint64_t cutoff,
                enum zp_chip_operation operation)
{
    if (!zp_tx_arm(&adapter->events, token, cutoff)) {
        return false;
    }

    k_spinlock_key_t key = k_spin_lock(&adapter->capture_lock);
    adapter->token = token;
    adapter->cutoff = cutoff;
    adapter->operation = operation;
    adapter->edge_valid = false;
    adapter->capture_open = false;
    k_spin_unlock(&adapter->capture_lock, key);
    return true;
}

static void open_capture(struct zp_sim_adapter *adapter)
{
    k_spinlock_key_t key = k_spin_lock(&adapter->capture_lock);
    adapter->capture_open = true;
    k_spin_unlock(&adapter->capture_lock, key);
}

bool zp_sim_dio(struct zp_sim_adapter *adapter, uint64_t token,
                enum zp_chip_operation operation, uint64_t end_us)
{
    k_spinlock_key_t key = k_spin_lock(&adapter->capture_lock);
    const bool accepted = adapter->capture_open && adapter->token == token &&
                          adapter->operation == operation && !adapter->edge_valid;
    if (accepted) {
        adapter->edge = (struct zp_sim_edge){zp_zephyr_now_us(), end_us};
        adapter->edge_valid = true;
    }
    k_spin_unlock(&adapter->capture_lock, key);
    if (accepted) {
        k_sem_give(&adapter->events.wake);
    }
    return accepted;
}

static bool read_chip(struct zp_sim_adapter *adapter, struct zp_chip_status *status)
{
    const bool read = zp_chip_read(adapter->chip, adapter->operation, status);
    /* A failed LR1110 read may already have consumed its read-to-clear
     * reset field. A subsequent clean register read cannot restore trust. */
    if (!read && adapter->chip->type == ZP_LR1110) {
        adapter->integrity_lost = true;
    }
    return read && !adapter->integrity_lost;
}

static bool confirmed_quiet(struct zp_sim_adapter *adapter, struct zp_chip_status status)
{
    return status.standby && adapter->chip->rf_quiet(adapter->chip->context);
}

static bool quiesce(void *context, uint64_t *confirmed)
{
    struct zp_sim_adapter *adapter = context;
    if (!owns(adapter)) {
        return false;
    }

    if (adapter->token) {
        /* Manager uses this path for CAD only. */
        if (adapter->operation == ZP_CHIP_TX) {
            return false;
        }
        struct zp_sim_edge edge;
        zp_radio_event ignored;
        zp_tx_fence(&adapter->events, adapter->token);
        snapshot(adapter, true, &edge);
        retire(adapter, false, confirmed, &ignored);
    }
    struct zp_chip_status status;
    adapter->integrity_lost = false; /* Explicit recovery, with no live token. */
    adapter->ready = zp_chip_standby(adapter->chip) &&
                     read_chip(adapter, &status) &&
                     confirmed_quiet(adapter, status) && prepare(adapter);
    *confirmed = zp_zephyr_now_us();
    return adapter->ready;
}

static bool configure(void *context, zp_radio_profile profile)
{
    struct zp_sim_adapter *adapter = context;
    if (!owns(adapter) || adapter->token || !adapter->ready) {
        return false;
    }
    adapter->ready = adapter->chip->configure(adapter->chip->context, profile, &adapter->cad);
    return adapter->ready;
}

static bool rx_busy(void *context)
{
    struct zp_sim_adapter *adapter = context;
    return !owns(adapter) || !adapter->ready || adapter->token;
}

static uint32_t reserve(void *context, size_t length)
{
    struct zp_sim_adapter *adapter = context;
    return length && length <= ZP_RADIO_MAX_FRAME ? adapter->bounds.airtime_us : 0;
}

static bool begin_cad(void *context, uint64_t token)
{
    struct zp_sim_adapter *adapter = context;
    const uint64_t dispatch = zp_zephyr_now_us();
    if (rx_busy(context) || UINT64_MAX - dispatch < adapter->bounds.cad_timeout_us) {
        return false;
    }
    if (!zp_chip_program_cad(adapter->chip, adapter->cad) ||
        !prepare_operation(adapter, ZP_CHIP_CAD) ||
        !arm(adapter, token, dispatch + adapter->bounds.cad_timeout_us, ZP_CHIP_CAD)) {
        adapter->ready = false;
        return false; /* The manager invokes quiesce on every failed CAD start. */
    }
    adapter->dispatch = dispatch;
    adapter->cad_started_by_us = UINT64_MAX;
    open_capture(adapter);
    if (!zp_chip_cad(adapter->chip)) {
        adapter->ready = false;
        return false;
    }
    /* The synchronous model starts CAD by successful command return. Use
     * that upper bound even if the operation started earlier during SPI. */
    adapter->cad_started_by_us = zp_zephyr_now_us();
    return true;
}

bool zp_sim_take_cad(struct zp_sim_adapter *adapter, zp_radio_event *event)
{
    struct zp_sim_edge edge;
    if (!owns(adapter) || !adapter->token || adapter->operation != ZP_CHIP_CAD ||
        !snapshot(adapter, false, &edge)) {
        return false;
    }
    struct zp_chip_status status;
    *event = (zp_radio_event){.token = adapter->token, .kind = ZP_RADIO_CAD_ERROR};
    if (zp_cad_edge_in_window(edge.captured_us, adapter->cad_started_by_us,
                              adapter->bounds.cad_min_us, adapter->cutoff) &&
        read_chip(adapter, &status) && confirmed_quiet(adapter, status) &&
        zp_cad_decision_in_window(zp_zephyr_now_us(), adapter->dispatch,
                                  adapter->bounds.cad_max_us)) {
        if (status.irq == ZP_CHIP_IRQ_CAD_CLEAR_FLAG) {
            event->kind = ZP_RADIO_CAD_CLEAR;
        } else if (status.irq == ZP_CHIP_IRQ_CAD_BUSY_FLAG) {
            event->kind = ZP_RADIO_CAD_BUSY;
        }
    }
    if (event->kind != ZP_RADIO_CAD_ERROR) {
        uint64_t ignored_us;
        zp_radio_event ignored_event;
        zp_tx_fence(&adapter->events, adapter->token);
        snapshot(adapter, true, &edge);
        retire(adapter, false, &ignored_us, &ignored_event);
    }
    return true;
}

static bool stop(void *context, uint64_t token, bool clock_changed,
                 uint64_t *observed, zp_radio_event *event);

static zp_radio_start begin_tx(void *context, uint64_t token, const uint8_t *frame,
                               size_t length, uint32_t airtime, uint64_t dispatch,
                               uint64_t deadline)
{
    struct zp_sim_adapter *adapter = context;
    if (rx_busy(context)) {
        return ZP_RADIO_START_NO_RF;
    }
    const uint64_t wait = (uint64_t)adapter->bounds.start_us + airtime +
                          adapter->bounds.irq_slack_us;
    const uint64_t pre_handoff_us = zp_zephyr_now_us();
    if (UINT64_MAX - dispatch <= wait || !arm(adapter, token, dispatch + wait, ZP_CHIP_TX)) {
        return ZP_RADIO_START_NO_RF;
    }
    adapter->dispatch = dispatch;
    adapter->latest_start = dispatch + adapter->bounds.start_us;
    adapter->airtime = airtime;
    const bool prepared = prepare_operation(adapter, ZP_CHIP_TX);
    if (prepared) {
        open_capture(adapter);
    } else {
        adapter->ready = false;
    }
    const uint64_t now = zp_zephyr_now_us();
    /* The model consumes one immediate, synchronous handoff. No delayed
     * trigger exists. A real SPI/PA path will need a measured remaining bound. */
    const bool missed = (deadline && adapter->latest_start >= deadline) ||
                        now > adapter->latest_start;
    const enum zp_sim_trigger trigger = missed || !prepared ? ZP_SIM_BLOCKED :
        adapter->chip->tx(adapter->chip->context, token, frame, length, airtime);
    if (trigger == ZP_SIM_BLOCKED) {
        /* Before preparation this token had no RF. If we skip handoff,
         * that observation remains valid: no command in preparation can
         * trigger TX and this executor will not attempt handoff later.
         * Recovery still runs even if preparation outlasted the IRQ cutoff. */
        const zp_radio_event evidence = {
            .kind = prepared && missed ? ZP_RADIO_TX_DEADLINE : ZP_RADIO_TX_NO_RF,
            .token = token, .captured_us = missed || !prepared ? pre_handoff_us : now,
        };
        zp_tx_publish(&adapter->events, &evidence);
    }
    return trigger == ZP_SIM_STARTED ? ZP_RADIO_STARTED : ZP_RADIO_START_UNCERTAIN;
}

static bool collect(struct zp_sim_adapter *adapter, struct zp_sim_edge edge)
{
    struct zp_chip_status status;
    if (!read_chip(adapter, &status)) {
        return false;
    }
    if (status.irq != ZP_CHIP_IRQ_TX_DONE_FLAG || !edge.end_us ||
        edge.end_us > edge.captured_us || edge.end_us <= adapter->dispatch ||
        edge.end_us > adapter->latest_start + adapter->airtime) {
        return false;
    }
    const zp_radio_event event = {
        .kind = ZP_RADIO_TX_DONE, .token = adapter->token,
        .end_us = edge.end_us, .latest_start_us = adapter->latest_start,
        .captured_us = edge.captured_us,
    };
    zp_tx_publish(&adapter->events, &event);
    return confirmed_quiet(adapter, status);
}

static bool take(void *context, uint64_t token, uint64_t through, zp_radio_event *event)
{
    struct zp_sim_adapter *adapter = context;
    struct zp_sim_edge edge;
    if (!owns(adapter) || token != adapter->token || !snapshot(adapter, false, &edge) ||
        edge.captured_us > through) {
        return false;
    }
    if (!collect(adapter, edge)) {
        *event = (zp_radio_event){
            .token = token, .captured_us = edge.captured_us, .kind = ZP_RADIO_TX_UNCERTAIN,
        };
        return true;
    }
    if (!zp_tx_take(&adapter->events, token, through, event)) {
        return false;
    }
    if (edge.captured_us > adapter->cutoff) {
        return true; /* Manager will stop/reserve on the post-cutoff poll. */
    }

    uint64_t observed;
    zp_tx_fence(&adapter->events, token);
    snapshot(adapter, true, &edge);
    retire(adapter, false, &observed, event);
    return true;
}

static bool stop(void *context, uint64_t token, bool clock_changed,
                 uint64_t *observed, zp_radio_event *event)
{
    struct zp_sim_adapter *adapter = context;
    if (!owns(adapter) || !zp_tx_fence(&adapter->events, token)) {
        *observed = zp_zephyr_now_us();
        return false;
    }

    struct zp_sim_edge edge;
    const bool before = snapshot(adapter, false, &edge);
    if (before && !clock_changed) {
        collect(adapter, edge);
    }
    const bool stopped = zp_chip_standby(adapter->chip);
    /* Close DIO admission only after the stop transaction, preserving an ISR
     * that happened during SPI even if the command failed. */
    const bool captured = snapshot(adapter, true, &edge);
    if (captured && !before && !clock_changed) {
        collect(adapter, edge);
    }

    struct zp_chip_status status;
    const bool quiet = read_chip(adapter, &status) &&
                       confirmed_quiet(adapter, status);
    retire(adapter, clock_changed, observed, event);
    adapter->ready = stopped && quiet && prepare(adapter);
    *observed = zp_zephyr_now_us();
    return adapter->ready;
}

zp_radio_driver zp_sim_adapter_init(struct zp_sim_adapter *adapter,
                                    struct zp_sim_chip *chip, struct zp_sim_bounds bounds)
{
    *adapter = (struct zp_sim_adapter){.chip = chip, .bounds = bounds};
    zp_tx_events_init(&adapter->events);
    return (zp_radio_driver){
        .claim = claim, .quiesce = quiesce, .configure = configure, .rx_busy = rx_busy,
        .reserve_us = reserve, .begin_cad = begin_cad,
        .min_cad_us = bounds.cad_min_us, .max_cad_us = bounds.cad_max_us,
        .max_tx_start_latency_us = bounds.start_us, .begin_tx = begin_tx,
        .take_tx_event = take, .stop_and_resolve = stop,
    };
}
