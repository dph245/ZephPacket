/* SPDX-License-Identifier: MIT */
#include <inttypes.h>
#include <zephyr/ztest.h>
#include "tx_events.h"
#include "offline_radio.h"
#include "zephpacket/classify.h"

#include "../../../tests/ax25/golden_vectors.h"
#include "../../../tests/rx/mesh_vectors.h"

enum { start_bound = 1000, airtime = 4000, irq_slack = 2000 };
static zp_radio manager;
static struct zp_tx_events events;
static uint64_t active_token;
static uint64_t cutoff;
static uint64_t dispatch;
static bool quiet;
static bool inject_on_stop;
static bool reject_pretrigger;
static bool triggered;

static bool claim(void *context)
{
    return context == &events;
}

static bool quiesce(void *context, uint64_t *observed)
{
    ARG_UNUSED(context);
    *observed = zp_zephyr_now_us();
    return quiet;
}

static bool configure(void *context, zp_radio_profile profile)
{
    ARG_UNUSED(context);
    return profile.id == 1;
}

static bool rx_busy(void *context)
{
    ARG_UNUSED(context);
    return false;
}

static uint32_t reserve(void *context, size_t length)
{
    ARG_UNUSED(context);
    ARG_UNUSED(length);
    return airtime;
}

static bool begin_cad(void *context, uint64_t token)
{
    ARG_UNUSED(context);
    active_token = token;
    return true;
}

static zp_radio_start begin_tx(void *context, uint64_t token, const uint8_t *frame,
                               size_t length, uint32_t reserve_us, uint64_t dispatch_us,
                               uint64_t deadline_us)
{
    const uint64_t now = zp_zephyr_now_us();
    if (deadline_us && now + start_bound >= deadline_us) {
        return ZP_RADIO_START_DEADLINE;
    }
    zassert_equal(token, active_token);
    zassert_equal(reserve_us, airtime);
    zassert_equal(length, 1);
    zassert_equal(frame[0], 0x37);
    dispatch = dispatch_us;
    cutoff = dispatch_us + start_bound + reserve_us + irq_slack;
    zassert_true(zp_tx_arm(context, token, cutoff));
    if (reject_pretrigger) {
        const zp_radio_event proof = {
            .kind = ZP_RADIO_TX_NO_RF, .token = token, .captured_us = now,
        };
        zassert_true(zp_tx_publish(context, &proof));
        return ZP_RADIO_START_UNCERTAIN;
    }
    triggered = true;
    return ZP_RADIO_STARTED;
}

static zp_radio_event completion(uint64_t captured)
{
    const zp_radio_event event = {
        .kind = ZP_RADIO_TX_DONE,
        .token = active_token,
        .end_us = dispatch + start_bound + airtime,
        .captured_us = captured,
        .latest_start_us = dispatch + start_bound,
    };
    return event;
}

static bool take(void *context, uint64_t token, uint64_t through, zp_radio_event *event)
{
    return zp_tx_take(context, token, through, event);
}

static bool stop_chip(void *context, uint64_t token)
{
    struct zp_tx_events *latch = context;
    zassert_equal(token, active_token);
    zassert_true(latch->fenced);
    if (inject_on_stop) {
        const zp_radio_event record = completion(zp_zephyr_now_us());
        zassert_true(zp_tx_publish(latch, &record));
    }
    return quiet;
}

static bool stop(void *context, uint64_t token, bool clock_changed,
                 uint64_t *observed, zp_radio_event *event)
{
    return zp_tx_stop_and_resolve(context, token, clock_changed, observed,
                                  event, stop_chip, context);
}

static void reset_test(void *fixture)
{
    ARG_UNUSED(fixture);
    const zp_radio_driver driver = {
        .claim = claim, .quiesce = quiesce, .configure = configure, .rx_busy = rx_busy,
        .reserve_us = reserve, .begin_cad = begin_cad, .min_cad_us = 100, .max_cad_us = 500,
        .max_tx_start_latency_us = start_bound, .begin_tx = begin_tx,
        .take_tx_event = take, .stop_and_resolve = stop,
    };
    const zp_radio_config config = {
        .bands = {{.window_us = 6400, .limit_us = 6000}},
        .cad_backoff_us = 500, .cad_timeout_us = 1000, .tx_irq_slack_us = irq_slack,
    };
    memset(&events, 0, sizeof(events));
    zp_tx_events_init(&events);
    quiet = true;
    inject_on_stop = false;
    reject_pretrigger = false;
    triggered = false;
    zassert_true(zp_radio_init(&manager, driver, &events, config,
                              (zp_radio_profile){.id = 1, .protocols = 1},
                              zp_zephyr_now_us()));
    zassert_false(zp_radio_faulted(&manager));
    k_msleep(8);
}

static void start(uint64_t deadline)
{
    const uint8_t frame = 0x37;
    const zp_radio_request request = {.deadline_us = deadline};
    uint64_t id;
    zp_radio_step(&manager, zp_zephyr_now_us(), NULL);
    zassert_equal(zp_radio_submit(&manager, request, &frame, sizeof(frame), &id),
                  ZP_RADIO_ACCEPTED);
    zp_radio_step(&manager, zp_zephyr_now_us(), NULL);
    const zp_radio_event cad = {.kind = ZP_RADIO_CAD_CLEAR, .token = active_token};
    zp_radio_step(&manager, zp_zephyr_now_us(), &cad);
}

static void expect_terminal(zp_radio_outcome outcome, zp_radio_reason reason,
                            uint32_t charged, uint64_t end_us)
{
    zp_radio_result result;
    zassert_true(zp_radio_take_result(&manager, &result));
    zassert_equal(result.outcome, outcome);
    zassert_equal(result.reason, reason);
    zassert_equal(result.charged_us, charged);
    zassert_equal(result.end_us, end_us);
    zassert_false(zp_radio_take_result(&manager, &result));
}

ZTEST(adapter, test_watchdog_wakes_after_equal_poll_without_irq)
{
    start(0);
    zassert_true(triggered);
    k_sleep(K_TIMEOUT_ABS_US(cutoff));
    zassert_equal(zp_zephyr_now_us(), cutoff);
    zp_radio_step(&manager, zp_zephyr_now_us(), NULL);
    zp_radio_result result;
    zassert_false(zp_radio_take_result(&manager, &result));

    zassert_ok(k_sem_take(&events.wake, K_MSEC(200)));
    zassert_true(zp_zephyr_now_us() > cutoff);
    printk("cutoff=%" PRIu64 " wake=%" PRIu64 " us\n", cutoff, zp_zephyr_now_us());
    zp_radio_step(&manager, zp_zephyr_now_us(), NULL);
    expect_terminal(ZP_RADIO_UNKNOWN, ZP_RADIO_TX_TIMEOUT, airtime, 0);
}

static void capture_at_boundary(struct k_timer *timer)
{
    ARG_UNUSED(timer);
    zassert_true(k_is_in_isr());
    zassert_equal(zp_zephyr_now_us(), cutoff);
    const zp_radio_event record = completion(zp_zephyr_now_us());
    zassert_true(zp_tx_publish(&events, &record));
}

K_TIMER_DEFINE(simulated_irq, capture_at_boundary, NULL);

ZTEST(adapter, test_boundary_irq_visible_to_late_executor)
{
    start(0);
    k_timer_start(&simulated_irq, K_TIMEOUT_ABS_US(cutoff), K_NO_WAIT);
    zassert_ok(k_sem_take(&events.wake, K_MSEC(200)));
    zassert_equal(zp_zephyr_now_us(), cutoff);

    /* Consume the IRQ wake here and leave the executor waiting for the timer. */
    zassert_ok(k_sem_take(&events.wake, K_MSEC(200)));
    zassert_true(zp_zephyr_now_us() > cutoff);
    printk("cutoff=%" PRIu64 " wake=%" PRIu64 " us\n", cutoff, zp_zephyr_now_us());
    zp_radio_step(&manager, zp_zephyr_now_us(), NULL);
    expect_terminal(ZP_RADIO_SENT, ZP_RADIO_COMPLETED, airtime,
                    dispatch + start_bound + airtime);
}

ZTEST(adapter, test_capture_during_stop_survives_failed_quiet_and_fences_old_token)
{
    start(0);
    const zp_radio_event uncertain = {
        .kind = ZP_RADIO_TX_UNCERTAIN, .token = active_token, .captured_us = dispatch,
    };
    zassert_true(zp_tx_publish(&events, &uncertain));
    k_sleep(K_TIMEOUT_ABS_US(dispatch + start_bound + airtime));
    quiet = false;
    inject_on_stop = true;
    zp_radio_disconnect(&manager, zp_zephyr_now_us(), 0);
    expect_terminal(ZP_RADIO_SENT, ZP_RADIO_COMPLETED, airtime,
                    dispatch + start_bound + airtime);
    zassert_true(zp_radio_faulted(&manager));
    zassert_true(zp_tx_arm(&events, active_token + 1, cutoff + 1000));
    const zp_radio_event old = completion(zp_zephyr_now_us());
    zassert_false(zp_tx_publish(&events, &old));
    zassert_true(zp_tx_fence(&events, active_token + 1));
    uint64_t closed;
    zp_radio_event untouched = {0};
    zassert_true(zp_tx_retire(&events, active_token + 1, false, &closed, &untouched));
    zassert_equal(untouched.token, 0);
}

ZTEST(adapter, test_no_rf_before_trigger)
{
    reject_pretrigger = true;
    start(0);
    zassert_false(triggered);
    expect_terminal(ZP_RADIO_NOT_SENT, ZP_RADIO_TX_FAILED, 0, 0);
}

ZTEST(adapter, test_late_capture_charges_reservation)
{
    start(0);
    zassert_ok(k_sem_take(&events.wake, K_MSEC(200)));
    const uint64_t after = zp_zephyr_now_us();
    zassert_true(after > cutoff);
    const zp_radio_event late = completion(after);
    zassert_true(zp_tx_publish(&events, &late));
    zp_radio_event observed;
    zassert_false(zp_tx_take(&events, active_token, cutoff, &observed));
    zassert_true(zp_tx_take(&events, active_token, after, &observed));
    zassert_equal(observed.captured_us, after);
    zp_radio_step(&manager, after, NULL);
    expect_terminal(ZP_RADIO_UNKNOWN, ZP_RADIO_TX_TIMEOUT, airtime, 0);
}

ZTEST(adapter, test_offline_gate_and_rx)
{
    static int radio;
    static int other_radio;
    const uint8_t frame = 0x37;
    zassert_true(zp_offline_claim(&radio));
    zassert_false(zp_offline_claim(&other_radio));
    zassert_false(zp_offline_submit(&radio, &frame, sizeof(frame)));
    zassert_false(zp_offline_submit(&other_radio, &frame, sizeof(frame)));
    uint8_t bytes[AX25_MAX_FRAME_SIZE];
    zassert_equal(zp_offline_mesh_rx(golden_ui, sizeof(golden_ui), true, bytes, sizeof(bytes), NULL), 0);
    for (size_t i = 0; i < ARRAY_SIZE(mesh_vectors); ++i) {
        const struct mesh_vector *vector = &mesh_vectors[i];
        memset(bytes, 0x55, sizeof(bytes));
        zassert_equal(zp_offline_mesh_rx(vector->data, vector->length, false, bytes, sizeof(bytes), NULL),
                      0, "%s failed PHY", vector->name);
        zassert_equal(zp_offline_mesh_rx(vector->data, vector->length, true, bytes, vector->length - 1, NULL),
                      0, "%s short destination", vector->name);
        for (size_t j = 0; j < sizeof(bytes); ++j) {
            zassert_equal(bytes[j], 0x55, "%s wrote after rejection", vector->name);
        }
        bool mesh = vector->reason == ZEPHPACKET_RX_OK;
        zassert_equal(zp_offline_mesh_rx(vector->data, vector->length, true, bytes, vector->length, NULL),
                      mesh ? vector->length : 0, "%s", vector->name);
        if (mesh) {
            zassert_mem_equal(bytes, vector->data, vector->length, "%s", vector->name);
        }
    }
}

ZTEST_SUITE(adapter, NULL, NULL, reset_test, NULL, NULL);
