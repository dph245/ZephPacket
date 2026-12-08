/* SPDX-License-Identifier: MIT */
#include "zephpacket/radio.h"
#include "zephpacket/classify.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../rx/mesh_vectors.h"

#define CHECK(expr) do { if (!(expr)) { \
    fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #expr); exit(1); \
} } while (0)

enum { TRACE_MAX = 1024, FAKE_IDLE = 0, FAKE_CAD, FAKE_TX };
enum injection_point { NO_INJECTION, ENTER_STOP, DURING_STOP, DRAIN_CAPTURE };

typedef struct {
    uint64_t call, start, end, token;
    uint32_t reserved;
    uint8_t band;
    uint8_t length;
    uint8_t bytes[ZP_RADIO_MAX_FRAME];
} transmission;

typedef struct {
    transmission trace[TRACE_MAX];
    size_t starts, tx_calls, cad_calls, config_calls, stop_calls;
    uint64_t now, token, last_deadline;
    zp_radio_profile profile;
    zp_radio_start start_status;
    zp_radio_event captured;
    zp_radio_event injected;
    enum injection_point injection_point;
    uint64_t retired_token, completion_during_begin;
    size_t take_calls, resolve_calls;
    unsigned operation;
    bool claimed, rx_busy, fail_cad, fail_stop, fail_config;
    bool capture_pending, defer_deadline, prove_uncertain_no_rf, start_without_rf;
    uint32_t stop_delay, trigger_delay, start_delay, no_rf_capture_delay;
} fake;

static bool claim(void *context)
{
    fake *device = context;
    if (device->claimed)
        return false;
    device->claimed = true;
    return true;
}

static void end_rf(fake *device, uint64_t end)
{
    transmission *tx = &device->trace[device->starts - 1];
    if (end < tx->end)
        tx->end = end;
}

static bool quiesce(void *context, uint64_t *confirmed)
{
    fake *device = context;
    ++device->stop_calls;
    if (device->fail_stop)
        return false;
    device->now += device->stop_delay;
    if (device->operation == FAKE_TX) {
        if (device->now <= device->trace[device->starts - 1].start)
            --device->starts;
        else
            end_rf(device, device->now);
    }
    device->operation = FAKE_IDLE;
    *confirmed = device->now;
    return true;
}

static bool configure(void *context, zp_radio_profile profile)
{
    fake *device = context;
    CHECK(device->claimed && device->operation == FAKE_IDLE);
    ++device->config_calls;
    device->profile = profile; /* Simulate a partial write even when configure fails. */
    if (device->fail_config)
        return false;
    return true;
}

static bool rx_busy(void *context)
{
    return ((fake *)context)->rx_busy;
}

static uint32_t reserve_us(void *context, size_t length)
{
    CHECK(((fake *)context)->claimed);
    return (uint32_t)length;
}

static bool begin_cad(void *context, uint64_t token)
{
    fake *device = context;
    CHECK(device->claimed && device->operation == FAKE_IDLE && !device->rx_busy);
    CHECK(token > device->token);
    device->token = token;
    device->operation = FAKE_CAD;
    ++device->cad_calls;
    return !device->fail_cad;
}

static zp_radio_start begin_tx(void *context, uint64_t token, const uint8_t *frame,
                               size_t length, uint32_t reserve, uint64_t dispatch,
                               uint64_t deadline)
{
    fake *device = context;
    CHECK(device->claimed && device->operation == FAKE_IDLE && device->token == token);
    CHECK(!device->rx_busy && device->profile.protocols && reserve == length);
    CHECK(dispatch == device->now);
    ++device->tx_calls;
    device->last_deadline = deadline;
    const uint64_t trigger = device->now + device->trigger_delay;
    const uint64_t start = trigger + device->start_delay;
    if (deadline && start >= deadline) {
        if (!device->defer_deadline)
            return ZP_RADIO_START_DEADLINE;
        device->captured = (zp_radio_event){.kind = ZP_RADIO_TX_DEADLINE, .token = token,
                                            .captured_us = trigger};
        device->capture_pending = true;
        return ZP_RADIO_STARTED;
    }
    if (device->start_status == ZP_RADIO_START_NO_RF)
        return ZP_RADIO_START_NO_RF;
    if (device->start_status == ZP_RADIO_START_UNCERTAIN && device->prove_uncertain_no_rf) {
        device->now += device->no_rf_capture_delay;
        device->captured = (zp_radio_event){.kind = ZP_RADIO_TX_NO_RF, .token = token,
                                            .captured_us = device->now};
        device->capture_pending = true;
        return ZP_RADIO_START_UNCERTAIN;
    }
    if (device->start_without_rf)
        return device->start_status;
    CHECK(device->starts < TRACE_MAX);
    if (device->starts)
        CHECK(device->trace[device->starts - 1].end <= device->now);
    transmission *tx = &device->trace[device->starts++];
    *tx = (transmission){
        .call = device->now, .start = start, .end = start + reserve, .token = token,
        .reserved = reserve,
        .band = device->profile.band, .length = (uint8_t)length,
    };
    memcpy(tx->bytes, frame, length);
    device->operation = FAKE_TX;
    if (device->completion_during_begin) {
        device->now = device->completion_during_begin;
        end_rf(device, device->now);
    }
    return device->start_status;
}

static bool take_tx_event(void *context, uint64_t token, uint64_t through, zp_radio_event *event)
{
    fake *device = context;
    ++device->take_calls;
    if (!device->capture_pending || device->captured.captured_us > through)
        return false;
    device->capture_pending = false;
    if (device->captured.token != token)
        return false;
    *event = device->captured;
    return true;
}

static void publish_capture(fake *device, zp_radio_event event)
{
    if (event.token != device->token || event.token <= device->retired_token)
        return;
    CHECK(!device->capture_pending || device->captured.token != event.token ||
          device->captured.kind == ZP_RADIO_TX_UNCERTAIN);
    device->captured = event;
    device->capture_pending = true;
}

static void inject_capture(fake *device, enum injection_point point)
{
    if (device->injection_point != point)
        return;
    CHECK(device->injected.captured_us <= device->now);
    publish_capture(device, device->injected);
    device->injection_point = NO_INJECTION;
}

static bool stop_and_resolve(void *context, uint64_t token, bool clock_changed,
                             uint64_t *observed_us, zp_radio_event *event)
{
    fake *device = context;
    CHECK(token == device->token && token > device->retired_token);
    ++device->resolve_calls;
    inject_capture(device, ENTER_STOP);
    if (device->injection_point == DURING_STOP) {
        CHECK(device->injected.captured_us >= device->now);
        device->now = device->injected.captured_us;
        inject_capture(device, DURING_STOP);
    }
    const bool quiet = quiesce(context, observed_us);
    inject_capture(device, DRAIN_CAPTURE); /* ISR handoff before closing the token. */
    if (!clock_changed && device->capture_pending && device->captured.token == token)
        *event = device->captured;
    device->retired_token = token;
    device->capture_pending = false;
    *observed_us = device->now;
    return quiet;
}

static const zp_radio_driver driver = {
    .claim = claim, .quiesce = quiesce, .configure = configure, .rx_busy = rx_busy,
    .reserve_us = reserve_us, .begin_cad = begin_cad, .begin_tx = begin_tx,
    .take_tx_event = take_tx_event, .stop_and_resolve = stop_and_resolve,
};

static const zp_radio_profile dual = {100, 0, 3};
static const zp_radio_profile mesh = {101, 0, 1};
static const zp_radio_profile other = {102, 1, 3};
static const zp_radio_config config = {{{1000, 100}, {1200, 130}}, 7, 5, 5};

static void init(zp_radio *radio, fake *device, zp_radio_config rules, zp_radio_profile profile)
{
    *device = (fake){0};
    CHECK(zp_radio_init(radio, driver, device, rules, profile, 0));
    CHECK(!zp_radio_faulted(radio));
}

static void step(zp_radio *radio, fake *device, uint64_t now)
{
    device->now = now;
    zp_radio_step(radio, now, NULL);
}

static void capture(fake *device, zp_radio_event_kind kind, uint64_t irq,
                    uint64_t end, uint32_t measured)
{
    CHECK(device->operation == FAKE_TX);
    const uint64_t start = device->trace[device->starts - 1].start;
    if (kind == ZP_RADIO_TX_DONE || kind == ZP_RADIO_TX_NO_RF || kind == ZP_RADIO_TX_DEADLINE) {
        end_rf(device, end);
        device->operation = FAKE_IDLE;
    }
    publish_capture(device, (zp_radio_event){.kind = kind, .token = device->token, .end_us = end,
                                            .airtime_us = measured, .captured_us = irq,
                                            .latest_start_us = start});
}

static void event(zp_radio *radio, fake *device, uint64_t now, zp_radio_event_kind kind,
                  uint64_t end, uint32_t measured)
{
    device->now = now;
    if (kind == ZP_RADIO_CAD_CLEAR || kind == ZP_RADIO_CAD_BUSY) {
        CHECK(device->operation == FAKE_CAD);
        device->operation = FAKE_IDLE;
    }
    if (kind <= ZP_RADIO_CAD_ERROR) {
        const zp_radio_event received = {.kind = kind, .token = device->token};
        zp_radio_step(radio, now, &received);
    } else {
        capture(device, kind, now, end, measured);
        zp_radio_step(radio, now, NULL);
    }
}

static uint64_t submit(zp_radio *radio, zp_radio_protocol protocol, zp_radio_class priority,
                       uint8_t cost, uint8_t marker, uint32_t owner, uint64_t first, uint64_t last)
{
    zp_radio_request request = {protocol, priority, owner, 0xfeed0000u + marker, first, last};
    uint8_t frame[255];
    memset(frame, marker, sizeof(frame));
    uint64_t id;
    CHECK(zp_radio_submit(radio, request, frame, cost, &id) == ZP_RADIO_ACCEPTED);
    memset(frame, 0, sizeof(frame)); /* The caller can immediately reuse the buffer. */
    return id;
}

static zp_radio_result result(zp_radio *radio, uint64_t id,
                              zp_radio_outcome outcome, zp_radio_reason reason)
{
    zp_radio_result report;
    CHECK(zp_radio_take_result(radio, &report));
    CHECK(report.id == id && report.outcome == outcome && report.reason == reason);
    return report;
}

static void no_result(zp_radio *radio)
{
    zp_radio_result discarded;
    CHECK(!zp_radio_take_result(radio, &discarded));
}

static void test_chip_completion_requires_opt_in_and_no_deadline(void)
{
    const uint64_t dispatch = 1000;
    const uint8_t airtime = 40;
    for (unsigned scenario = 0; scenario < 3; ++scenario) {
        zp_radio radio;
        fake device = {0};
        zp_radio_driver test_driver = driver;
        test_driver.allow_chip_done = scenario != 1;
        CHECK(zp_radio_init(&radio, test_driver, &device, config, dual, 0));
        const uint64_t id = submit(&radio, ZP_RADIO_AX25, ZP_RADIO_DATA, airtime, 0x43,
                                   1, 0, scenario == 2 ? dispatch + 100 : 0);
        step(&radio, &device, dispatch);
        event(&radio, &device, dispatch, ZP_RADIO_CAD_CLEAR, 0, 0);
        CHECK(device.operation == FAKE_TX);
        device.operation = FAKE_IDLE;
        publish_capture(&device, (zp_radio_event){.token = device.token, .kind = ZP_RADIO_TX_CHIP_DONE,
                                                 .captured_us = dispatch + airtime});
        step(&radio, &device, dispatch + airtime);
        const zp_radio_result report = scenario == 0 ?
            result(&radio, id, ZP_RADIO_SENT, ZP_RADIO_COMPLETED) :
            result(&radio, id, ZP_RADIO_UNKNOWN, ZP_RADIO_DRIVER_FAULT);
        CHECK(report.charged_us == airtime && report.measured_us == 0 && report.end_us == 0);
        CHECK(zp_radio_faulted(&radio) == (scenario != 0));
        no_result(&radio);
    }
}

static void test_lifecycle(void)
{
    zp_radio radio, second;
    fake device;
    init(&radio, &device, config, dual);
    CHECK(!zp_radio_init(&second, driver, &device, config, dual, 0));
    const uint64_t id = submit(&radio, ZP_RADIO_AX25, ZP_RADIO_CONTROL, 12, 0xa2, 77, 0, 0);
    step(&radio, &device, 999);
    CHECK(!device.cad_calls);
    device.rx_busy = true;
    step(&radio, &device, 1000);
    CHECK(!device.cad_calls);
    device.rx_busy = false;
    step(&radio, &device, 1001);
    const uint64_t old_token = device.token;
    event(&radio, &device, 1002, ZP_RADIO_CAD_BUSY, 0, 0);
    step(&radio, &device, 1006);
    CHECK(device.cad_calls == 1);
    step(&radio, &device, 1007);
    CHECK(device.cad_calls == 2 && device.token != old_token);
    const zp_radio_event stale = {.kind = ZP_RADIO_CAD_CLEAR, .token = old_token};
    zp_radio_step(&radio, 1007, &stale);
    CHECK(!device.tx_calls);
    device.rx_busy = true;
    event(&radio, &device, 1008, ZP_RADIO_CAD_CLEAR, 0, 0);
    CHECK(!device.tx_calls);
    device.rx_busy = false;
    step(&radio, &device, 1013);
    event(&radio, &device, 1014, ZP_RADIO_CAD_CLEAR, 0, 0);
    CHECK(device.tx_calls == 1 && device.trace[0].bytes[0] == 0xa2 &&
          device.trace[0].bytes[11] == 0xa2);
    CHECK(!zp_radio_set_profile(&radio, 1014, mesh));
    no_result(&radio);
    event(&radio, &device, 1026, ZP_RADIO_TX_DONE, 1024, 10);
    zp_radio_result report = result(&radio, id, ZP_RADIO_SENT, ZP_RADIO_COMPLETED);
    CHECK(report.end_us == 1024 && report.charged_us == 10 && report.measured_us == 10);
    CHECK(report.profile_id == dual.id && report.owner == 77 && report.tag == 0xfeed00a2u);
    device.capture_pending = true; /* Re-deliver the immutable captured record. */
    step(&radio, &device, 1026);
    no_result(&radio);

    const uint64_t expires = submit(&radio, ZP_RADIO_MESHCORE, ZP_RADIO_DATA, 12, 1, 0, 1030, 1035);
    step(&radio, &device, 1029);
    CHECK(device.operation == FAKE_IDLE);
    step(&radio, &device, 1030);
    event(&radio, &device, 1035, ZP_RADIO_CAD_CLEAR, 0, 0);
    CHECK(device.tx_calls == 1);
    result(&radio, expires, ZP_RADIO_NOT_SENT, ZP_RADIO_DEADLINE);
    no_result(&radio);
}

static void test_queues(void)
{
    zp_radio radio;
    fake device;
    init(&radio, &device, config, dual);
    for (unsigned protocol = 0; protocol < ZP_RADIO_PROTOCOLS; ++protocol) {
        submit(&radio, (zp_radio_protocol)protocol, ZP_RADIO_CONTROL, 12, 1, 1, 0, 0);
        for (unsigned j = 0; j < 3; ++j)
            submit(&radio, (zp_radio_protocol)protocol, ZP_RADIO_DATA, 12, 1, 1, 0, 0);
        zp_radio_request admin = {.protocol = (zp_radio_protocol)protocol, .priority = ZP_RADIO_ADMIN};
        uint8_t raw = 1;
        uint64_t id = 0;
        CHECK(zp_radio_submit(&radio, admin, &raw, 1, &id) == ZP_RADIO_FULL && id == 0);
    }
    zp_radio_disconnect(&radio, 1, 1);
    uint64_t seen = 0;
    for (unsigned i = 0; i < 8; ++i) {
        zp_radio_result report;
        CHECK(zp_radio_take_result(&radio, &report) && report.id >= 1 && report.id <= 8);
        CHECK(report.outcome == ZP_RADIO_NOT_SENT && report.reason == ZP_RADIO_DISCONNECTED);
        CHECK(!(seen & (UINT64_C(1) << report.id)));
        seen |= UINT64_C(1) << report.id;
    }
    no_result(&radio);
    CHECK(!device.tx_calls);
    CHECK(submit(&radio, ZP_RADIO_MESHCORE, ZP_RADIO_ADMIN, 5, 2, 2, 0, 0) == 9);
    device.now = 2;
    CHECK(zp_radio_set_profile(&radio, 2, mesh));
    result(&radio, 9, ZP_RADIO_NOT_SENT, ZP_RADIO_PROFILE_CHANGED);
    uint8_t raw[101] = {0};
    uint64_t id;
    zp_radio_request req = {.protocol = ZP_RADIO_AX25};
    CHECK(zp_radio_submit(&radio, req, raw, 1, &id) == ZP_RADIO_DISABLED);
    req.protocol = ZP_RADIO_MESHCORE;
    CHECK(zp_radio_submit(&radio, req, raw, sizeof(raw), &id) == ZP_RADIO_IMPOSSIBLE);
    CHECK(zp_radio_submit(&radio, req, raw, 256, &id) == ZP_RADIO_INVALID);
}

static void test_faults(void)
{
    zp_radio radio;
    fake device;
    init(&radio, &device, config, dual);
    uint64_t id = submit(&radio, ZP_RADIO_MESHCORE, ZP_RADIO_DATA, 20, 1, 2, 0, 0);
    step(&radio, &device, 1000);
    step(&radio, &device, 1007);
    result(&radio, id, ZP_RADIO_NOT_SENT, ZP_RADIO_CAD_TIMEOUT);

    id = submit(&radio, ZP_RADIO_MESHCORE, ZP_RADIO_DATA, 20, 1, 2, 0, 0);
    device.fail_cad = true;
    step(&radio, &device, 1008);
    result(&radio, id, ZP_RADIO_NOT_SENT, ZP_RADIO_CAD_FAILED);
    device.fail_cad = false;

    id = submit(&radio, ZP_RADIO_MESHCORE, ZP_RADIO_DATA, 100, 1, 2, 0, 0);
    step(&radio, &device, 1010);
    device.start_status = ZP_RADIO_START_NO_RF;
    event(&radio, &device, 1011, ZP_RADIO_CAD_CLEAR, 0, 0);
    CHECK(result(&radio, id, ZP_RADIO_NOT_SENT, ZP_RADIO_TX_FAILED).charged_us == 0);

    id = submit(&radio, ZP_RADIO_AX25, ZP_RADIO_DATA, 30, 2, 2, 0, 0);
    step(&radio, &device, 1012);
    device.start_status = ZP_RADIO_STARTED;
    event(&radio, &device, 1013, ZP_RADIO_CAD_CLEAR, 0, 0);
    event(&radio, &device, 1015, ZP_RADIO_TX_NO_RF, 1013, 0);
    CHECK(result(&radio, id, ZP_RADIO_NOT_SENT, ZP_RADIO_TX_FAILED).charged_us == 0);

    id = submit(&radio, ZP_RADIO_AX25, ZP_RADIO_DATA, 20, 2, 2, 0, 0);
    step(&radio, &device, 1016);
    device.start_status = ZP_RADIO_START_UNCERTAIN;
    event(&radio, &device, 1017, ZP_RADIO_CAD_CLEAR, 0, 0);
    CHECK(result(&radio, id, ZP_RADIO_UNKNOWN, ZP_RADIO_TX_FAILED).charged_us == 20);

    id = submit(&radio, ZP_RADIO_AX25, ZP_RADIO_DATA, 30, 2, 2, 0, 0);
    step(&radio, &device, 1018);
    device.start_status = ZP_RADIO_STARTED;
    event(&radio, &device, 1019, ZP_RADIO_CAD_CLEAR, 0, 0);
    step(&radio, &device, 1055);
    CHECK(result(&radio, id, ZP_RADIO_UNKNOWN, ZP_RADIO_TX_TIMEOUT).charged_us == 30);
    device.captured = (zp_radio_event){.kind = ZP_RADIO_TX_DONE, .token = device.token,
                                       .end_us = 1049, .airtime_us = 30, .captured_us = 1055,
                                       .latest_start_us = 1019};
    device.capture_pending = true;
    step(&radio, &device, 1055);
    no_result(&radio);

    id = submit(&radio, ZP_RADIO_MESHCORE, ZP_RADIO_DATA, 30, 3, 2, 0, 0);
    step(&radio, &device, 1056);
    event(&radio, &device, 1057, ZP_RADIO_CAD_CLEAR, 0, 0);
    device.now = 1058;
    device.stop_delay = 3;
    zp_radio_disconnect(&radio, 1058, 2);
    CHECK(device.now == 1061 && device.trace[device.starts - 1].end == 1061);
    CHECK(result(&radio, id, ZP_RADIO_UNKNOWN, ZP_RADIO_DISCONNECTED).charged_us == 30);
    device.stop_delay = 0;

    id = submit(&radio, ZP_RADIO_AX25, ZP_RADIO_DATA, 20, 4, 2, 0, 0);
    step(&radio, &device, 1062);
    event(&radio, &device, 1063, ZP_RADIO_CAD_CLEAR, 0, 0);
    device.fail_stop = true;
    event(&radio, &device, 1064, ZP_RADIO_TX_UNCERTAIN, 0, 0);
    CHECK(zp_radio_faulted(&radio));
    CHECK(result(&radio, id, ZP_RADIO_UNKNOWN, ZP_RADIO_TX_FAILED).charged_us == 20);
    device.now = 1100;
    CHECK(!zp_radio_reset(&radio, 1100));
    device.fail_stop = false;
    device.stop_delay = 2;
    CHECK(zp_radio_reset(&radio, 1100));
    id = submit(&radio, ZP_RADIO_MESHCORE, ZP_RADIO_ADMIN, 100, 3, 2, 0, 0);
    step(&radio, &device, 2101);
    CHECK(device.operation == FAKE_IDLE);
    step(&radio, &device, 2102);
    CHECK(device.operation == FAKE_CAD);
    event(&radio, &device, 2103, ZP_RADIO_CAD_CLEAR, 0, 0);
    step(&radio, &device, 2102); /* Inject a regressed executor time during TX. */
    CHECK(zp_radio_faulted(&radio));
    CHECK(result(&radio, id, ZP_RADIO_UNKNOWN, ZP_RADIO_CLOCK_FAULT).end_us == 0);
    no_result(&radio);
}

static void test_busy_and_recovery(void)
{
    zp_radio radio;
    fake device;
    init(&radio, &device, config, dual);
    uint64_t id = submit(&radio, ZP_RADIO_AX25, ZP_RADIO_DATA, 50, 1, 3, 0, 1100);
    for (uint64_t time = 1000; time < 1100; time += 5) {
        step(&radio, &device, time);
        event(&radio, &device, time, ZP_RADIO_CAD_BUSY, 0, 0);
    }
    no_result(&radio);
    step(&radio, &device, 1100);
    result(&radio, id, ZP_RADIO_NOT_SENT, ZP_RADIO_DEADLINE);
    CHECK(device.cad_calls == 20 && device.tx_calls == 0);

    id = submit(&radio, ZP_RADIO_AX25, ZP_RADIO_DATA, 50, 1, 3, 0, 0);
    step(&radio, &device, 1101);
    event(&radio, &device, 1102, ZP_RADIO_CAD_CLEAR, 0, 0);
    const uint64_t old_token = device.token;
    device.now = 1103;
    CHECK(zp_radio_reset(&radio, 1103));
    CHECK(result(&radio, id, ZP_RADIO_UNKNOWN, ZP_RADIO_RESET).charged_us == 50);
    id = submit(&radio, ZP_RADIO_MESHCORE, ZP_RADIO_DATA, 100, 2, 4, 0, 0);
    step(&radio, &device, 2102);
    CHECK(device.operation == FAKE_IDLE);
    step(&radio, &device, 2103);
    device.captured = (zp_radio_event){.kind = ZP_RADIO_TX_DONE, .token = old_token,
                                       .end_us = 1103, .airtime_us = 1, .captured_us = 1103,
                                       .latest_start_us = 1102};
    device.capture_pending = true;
    CHECK(device.tx_calls == 1 && device.operation == FAKE_CAD);
    event(&radio, &device, 2104, ZP_RADIO_CAD_CLEAR, 0, 0);
    step(&radio, &device, 2105);
    no_result(&radio);
    event(&radio, &device, 2204, ZP_RADIO_TX_DONE, 2204, 101);
    CHECK(zp_radio_faulted(&radio));
    CHECK(result(&radio, id, ZP_RADIO_UNKNOWN, ZP_RADIO_DRIVER_FAULT).charged_us == 100);
    no_result(&radio);
}

static void clear_and_send(zp_radio *radio, fake *device, uint64_t start, uint32_t length)
{
    step(radio, device, start);
    CHECK(device->operation == FAKE_CAD);
    event(radio, device, start, ZP_RADIO_CAD_CLEAR, 0, 0);
    CHECK(device->operation == FAKE_TX);
    event(radio, device, start + length, ZP_RADIO_TX_DONE, start + length, length);
}

static void test_physical_start_deadline(void)
{
    for (unsigned scenario = 0; scenario < 4; ++scenario) {
        zp_radio radio;
        static fake device;
        device = (fake){0};
        zp_radio_driver bounded = driver;
        bounded.max_tx_start_latency_us = scenario == 3 ? 5 : 4;
        device.trigger_delay = scenario == 2 ? 3 : 2;
        device.start_delay = scenario == 0 ? 2 : 3;
        device.defer_deadline = scenario == 2;
        CHECK(zp_radio_init(&radio, bounded, &device, config, dual, 0));
        const uint64_t id = submit(&radio, ZP_RADIO_AX25, ZP_RADIO_DATA, 10, 4, 1, 0, 1006);
        step(&radio, &device, 1000);
        event(&radio, &device, 1001, ZP_RADIO_CAD_CLEAR, 0, 0);

        if (scenario == 0) {
            CHECK(device.tx_calls == 1 && device.last_deadline == 1006);
            CHECK(device.starts == 1 && device.trace[0].call == 1001);
            CHECK(device.trace[0].start == 1005);
            capture(&device, ZP_RADIO_TX_DONE, 1016, 1015, 10);
            step(&radio, &device, 1030);
            CHECK(result(&radio, id, ZP_RADIO_SENT, ZP_RADIO_COMPLETED).end_us == 1015);
        } else {
            CHECK(device.starts == 0);
            if (scenario == 3) {
                CHECK(!device.tx_calls); /* The manager's bound already reaches the deadline. */
            } else {
                CHECK(device.tx_calls == 1 && device.last_deadline == 1006);
                if (scenario == 2) {
                    no_result(&radio);
                    step(&radio, &device, 1003);
                    no_result(&radio);
                    step(&radio, &device, 1007);
                }
            }
            CHECK(result(&radio, id, ZP_RADIO_NOT_SENT, ZP_RADIO_DEADLINE).charged_us == 0);
        }
        no_result(&radio);
    }
}

static void test_irq_capture_cutoff(void)
{
    for (unsigned scenario = 0; scenario < 3; ++scenario) {
        zp_radio radio;
        static fake device;
        init(&radio, &device, config, dual);
        const uint64_t id = submit(&radio, ZP_RADIO_AX25, ZP_RADIO_CONTROL, 10, 4, 1, 0, 0);
        step(&radio, &device, 1000);
        event(&radio, &device, 1000, ZP_RADIO_CAD_CLEAR, 0, 0);
        step(&radio, &device, 1015); /* Timer runs before a possible last-tick IRQ. */
        no_result(&radio);
        if (scenario < 2)
            capture(&device, ZP_RADIO_TX_DONE, 1015 + scenario, 1010, 10);

        /* The first post-cutoff tick settles even without an IRQ wake.
         * Only the last-tick capture can win.
         */
        step(&radio, &device, 1016);
        if (scenario == 0) {
            const zp_radio_result report = result(&radio, id, ZP_RADIO_SENT, ZP_RADIO_COMPLETED);
            CHECK(report.end_us == 1010 && report.measured_us == 10);
            device.capture_pending = true;
        } else {
            const zp_radio_result report = result(&radio, id, ZP_RADIO_UNKNOWN, ZP_RADIO_TX_TIMEOUT);
            CHECK(!report.end_us && report.charged_us == 10);
        }
        step(&radio, &device, 1050);
        no_result(&radio);
    }
}

static void test_active_tx_settlement(void)
{
    enum action { TIMER, DISCONNECT, RESET, RESET_FAIL, PROFILE, OTHER_OWNER };
    enum evidence { DONE, DONE_UNMEASURED, NO_RF, DEADLINE, UNCERTAIN, LATE, MISSING, INVALID };
    static const zp_radio_event_kind kinds[] = {
        ZP_RADIO_TX_DONE, ZP_RADIO_TX_DONE, ZP_RADIO_TX_NO_RF, ZP_RADIO_TX_DEADLINE,
        ZP_RADIO_TX_UNCERTAIN, ZP_RADIO_TX_DONE, ZP_RADIO_TX_DONE, ZP_RADIO_TX_DONE
    };
    static const zp_radio_reason interrupted[] = {
        ZP_RADIO_TX_TIMEOUT, ZP_RADIO_DISCONNECTED, ZP_RADIO_RESET, ZP_RADIO_RESET,
        ZP_RADIO_TX_TIMEOUT, ZP_RADIO_TX_TIMEOUT
    };
    for (enum action action = TIMER; action <= OTHER_OWNER; ++action) {
        for (enum evidence evidence = DONE; evidence <= INVALID; ++evidence) {
            zp_radio radio;
            static fake device;
            init(&radio, &device, config, dual);
            const uint64_t id = submit(&radio, ZP_RADIO_AX25, ZP_RADIO_CONTROL, 10, 4, 1, 0, 0);
            step(&radio, &device, 1000);
            event(&radio, &device, 1000, ZP_RADIO_CAD_CLEAR, 0, 0);
            if (evidence != MISSING)
                capture(&device, kinds[evidence], evidence == LATE ? 1016 : 1015,
                        evidence == NO_RF || evidence == DEADLINE ? 1000 : 1008,
                        evidence == INVALID ? 11u : (kinds[evidence] == ZP_RADIO_TX_DONE &&
                                                     evidence != DONE_UNMEASURED ? 8u : 0u));
            const size_t stops = device.stop_calls;
            device.now = 1030;
            switch (action) {
            case TIMER:
                step(&radio, &device, 1030);
                break;
            case DISCONNECT:
                zp_radio_disconnect(&radio, 1030, 1);
                break;
            case RESET:
            case RESET_FAIL:
                device.fail_stop = action == RESET_FAIL;
                CHECK(zp_radio_reset(&radio, 1030) == !device.fail_stop);
                break;
            case PROFILE:
                CHECK(!zp_radio_set_profile(&radio, 1030, other));
                CHECK(device.profile.id == dual.id);
                no_result(&radio);
                step(&radio, &device, 1030);
                break;
            case OTHER_OWNER:
                zp_radio_disconnect(&radio, 1030, 2);
                if (evidence == LATE || evidence == MISSING)
                    no_result(&radio);
                step(&radio, &device, 1030);
                break;
            }

            const bool sent = evidence == DONE || evidence == DONE_UNMEASURED;
            const bool not_sent = evidence == NO_RF || evidence == DEADLINE;
            zp_radio_reason reason = interrupted[action];
            if (sent)
                reason = ZP_RADIO_COMPLETED;
            else if (evidence == INVALID)
                reason = ZP_RADIO_DRIVER_FAULT;
            else if (evidence == DEADLINE)
                reason = ZP_RADIO_DEADLINE;
            else if (evidence == NO_RF || evidence == UNCERTAIN)
                reason = ZP_RADIO_TX_FAILED;
            const zp_radio_result report = result(&radio, id,
                sent ? ZP_RADIO_SENT : (not_sent ? ZP_RADIO_NOT_SENT : ZP_RADIO_UNKNOWN), reason);
            CHECK(report.end_us == (sent ? 1008u : 0u));
            CHECK(report.measured_us == (evidence == DONE ? 8u : 0u));
            CHECK(report.charged_us == (not_sent ? 0u : (evidence == DONE ? 8u : 10u)));
            const bool stopped = action != OTHER_OWNER || (!sent && !not_sent);
            CHECK(device.stop_calls == stops + (stopped ? 1u : 0u));
            CHECK(device.resolve_calls == (stopped ? 1u : 0u));
            CHECK(zp_radio_faulted(&radio) == (action == RESET_FAIL ||
                                              (evidence == INVALID && action != RESET)));
            step(&radio, &device, 1031);
            no_result(&radio);
        }
    }
}

static void test_uncertain_start_with_record(void)
{
    zp_radio radio;
    static fake device;
    init(&radio, &device, config, dual);
    const uint64_t id = submit(&radio, ZP_RADIO_AX25, ZP_RADIO_CONTROL, 10, 4, 1, 0, 0);
    step(&radio, &device, 1000);
    device.start_status = ZP_RADIO_START_UNCERTAIN;
    device.prove_uncertain_no_rf = true;
    device.no_rf_capture_delay = 1; /* Review probe: after dispatch, before begin_tx returns. */
    event(&radio, &device, 1000, ZP_RADIO_CAD_CLEAR, 0, 0);
    CHECK(!device.starts && device.resolve_calls == 1 && !device.capture_pending);
    CHECK(result(&radio, id, ZP_RADIO_NOT_SENT, ZP_RADIO_TX_FAILED).charged_us == 0);
    no_result(&radio);
}

static void test_completion_after_executor_sample(void)
{
    for (unsigned reset = 0; reset < 2; ++reset) {
        zp_radio radio;
        static fake device;
        init(&radio, &device, config, dual);
        const uint64_t id = submit(&radio, ZP_RADIO_AX25, ZP_RADIO_CONTROL, 10, 4, 1, 0, 0);
        step(&radio, &device, 1000);
        event(&radio, &device, 1000, ZP_RADIO_CAD_CLEAR, 0, 0);
        device.now = 1008;
        capture(&device, ZP_RADIO_TX_DONE, 1008, 1008, 8);
        if (reset)
            CHECK(zp_radio_reset(&radio, 1007));
        else
            zp_radio_disconnect(&radio, 1007, 1);
        const zp_radio_result report = result(&radio, id, ZP_RADIO_SENT, ZP_RADIO_COMPLETED);
        CHECK(report.end_us == 1008 && report.charged_us == 8);
        CHECK(device.resolve_calls == 1 && !device.capture_pending);
        no_result(&radio);
    }
}

static void test_stop_capture_order(void)
{
    enum action { TIMER, DISCONNECT, RESET, UNCERTAIN_START, NEW_CLOCK };
    static const zp_radio_reason interrupted[] = {
        ZP_RADIO_TX_TIMEOUT, ZP_RADIO_DISCONNECTED, ZP_RADIO_RESET,
        ZP_RADIO_TX_FAILED, ZP_RADIO_RESET
    };
    for (enum action action = TIMER; action <= NEW_CLOCK; ++action) {
        for (enum injection_point point = NO_INJECTION; point <= DRAIN_CAPTURE; ++point) {
            for (unsigned no_rf = 0; no_rf < 2; ++no_rf) {
                for (unsigned fail = 0; fail < 2; ++fail) {
                    zp_radio radio;
                    static fake device;
                    init(&radio, &device, config, dual);
                    const uint64_t id = submit(&radio, ZP_RADIO_AX25, ZP_RADIO_CONTROL,
                                               10, 4, 1, 0, 0);
                    step(&radio, &device, 1000);
                    device.start_without_rf = no_rf != 0;
                    const uint64_t call = action == TIMER ? 1016 :
                                          action == UNCERTAIN_START ? 1000 : 1008;
                    const uint64_t end = action == UNCERTAIN_START ? 1001 : 1008;
                    const uint64_t before_stop = action == TIMER ? 1015 : end;
                    const uint64_t capture_at = point == DURING_STOP ? (call > end ? call : end) + 1
                                                                    : before_stop;
                    device.injected = (zp_radio_event){
                        .token = device.token, .kind = no_rf ? ZP_RADIO_TX_NO_RF : ZP_RADIO_TX_DONE,
                        .captured_us = capture_at, .end_us = end, .latest_start_us = 1000,
                        .airtime_us = (uint32_t)(end - 1000)
                    };
                    if (action == UNCERTAIN_START) {
                        device.start_status = ZP_RADIO_START_UNCERTAIN;
                        if (point != NO_INJECTION) {
                            if (no_rf)
                                device.injected.captured_us = call + (point == DURING_STOP ? 1u : 0u);
                            else
                                device.completion_during_begin = end;
                        }
                    } else {
                        event(&radio, &device, 1000, ZP_RADIO_CAD_CLEAR, 0, 0);
                        if (!no_rf && point != NO_INJECTION)
                            end_rf(&device, end);
                    }
                    device.injection_point = point;
                    device.fail_stop = fail != 0;
                    device.now = call;
                    switch (action) {
                    case TIMER:
                        step(&radio, &device, call);
                        break;
                    case DISCONNECT:
                        zp_radio_disconnect(&radio, call, 1);
                        break;
                    case RESET:
                        CHECK(zp_radio_reset(&radio, call) == !fail);
                        break;
                    case UNCERTAIN_START:
                        event(&radio, &device, call, ZP_RADIO_CAD_CLEAR, 0, 0);
                        break;
                    case NEW_CLOCK:
                        CHECK(zp_radio_reset_new_clock(&radio, call) == !fail);
                        break;
                    }

                    const bool proven = point != NO_INJECTION && action != NEW_CLOCK &&
                                        !(action == TIMER && point == DURING_STOP);
                    const zp_radio_result report = result(&radio, id,
                        !proven ? ZP_RADIO_UNKNOWN : no_rf ? ZP_RADIO_NOT_SENT : ZP_RADIO_SENT,
                        !proven ? interrupted[action] : no_rf ? ZP_RADIO_TX_FAILED : ZP_RADIO_COMPLETED);
                    CHECK(report.charged_us == (!proven ? 10u : no_rf ? 0u : end - 1000));
                    CHECK(report.end_us == (proven && !no_rf ? end : 0u));
                    CHECK(device.resolve_calls == 1 && !device.take_calls && !device.capture_pending);
                    CHECK(zp_radio_faulted(&radio) == (fail != 0));
                    publish_capture(&device, device.injected); /* Callback after token closure. */
                    CHECK(!device.capture_pending);
                    no_result(&radio);
                }
            }
        }
    }
}

static void test_uncertain_capture_followed_by_completion(void)
{
    zp_radio radio;
    static fake device;
    init(&radio, &device, config, dual);
    const uint64_t id = submit(&radio, ZP_RADIO_AX25, ZP_RADIO_CONTROL, 10, 4, 1, 0, 0);
    step(&radio, &device, 1000);
    event(&radio, &device, 1000, ZP_RADIO_CAD_CLEAR, 0, 0);
    capture(&device, ZP_RADIO_TX_UNCERTAIN, 1007, 0, 0);
    end_rf(&device, 1008);
    device.injection_point = DURING_STOP;
    device.injected = (zp_radio_event){.token = device.token, .kind = ZP_RADIO_TX_DONE,
        .captured_us = 1008, .end_us = 1008, .latest_start_us = 1000, .airtime_us = 8};
    step(&radio, &device, 1007);
    CHECK(result(&radio, id, ZP_RADIO_SENT, ZP_RADIO_COMPLETED).end_us == 1008);
    CHECK(device.resolve_calls == 1 && device.take_calls == 1 && !device.capture_pending);

    const uint64_t next = submit(&radio, ZP_RADIO_AX25, ZP_RADIO_CONTROL, 10, 5, 1, 0, 0);
    step(&radio, &device, 1010);
    event(&radio, &device, 1010, ZP_RADIO_CAD_CLEAR, 0, 0);
    capture(&device, ZP_RADIO_TX_DONE, 1019, 1018, 8);
    publish_capture(&device, device.injected); /* Old callback cannot replace the new record. */
    step(&radio, &device, 1019);
    CHECK(result(&radio, next, ZP_RADIO_SENT, ZP_RADIO_COMPLETED).end_us == 1018);
    no_result(&radio);
}

static void test_irq_cutoff_at_clock_limit(void)
{
    zp_radio radio;
    static fake device;
    init(&radio, &device, config, dual);
    const uint64_t id = submit(&radio, ZP_RADIO_AX25, ZP_RADIO_CONTROL, 10, 4, 1, 0, 0);
    const uint64_t dispatch = UINT64_MAX - 15;
    step(&radio, &device, dispatch);
    event(&radio, &device, dispatch, ZP_RADIO_CAD_CLEAR, 0, 0);
    CHECK(!device.tx_calls);
    CHECK(result(&radio, id, ZP_RADIO_NOT_SENT, ZP_RADIO_CLOCK_FAULT).charged_us == 0);
    no_result(&radio);
}

static void test_clock_change_during_tx(void)
{
    for (unsigned scenario = 0; scenario < 3; ++scenario) {
        zp_radio radio;
        static fake device;
        init(&radio, &device, config, dual);
        const uint64_t settled = submit(&radio, ZP_RADIO_AX25, ZP_RADIO_CONTROL, 10, 4, 1, 0, 0);
        clear_and_send(&radio, &device, 1000, 10);
        const uint64_t active = submit(&radio, ZP_RADIO_MESHCORE, ZP_RADIO_DATA, 10, 5, 1, 0, 0);
        step(&radio, &device, 1010);
        event(&radio, &device, 1010, ZP_RADIO_CAD_CLEAR, 0, 0);
        capture(&device, ZP_RADIO_TX_DONE, 1018, 1018, 8);
        if (scenario == 0) {
            step(&radio, &device, 100);
            CHECK(zp_radio_faulted(&radio));
            CHECK(zp_radio_reset(&radio, 100));
        } else if (scenario == 1) {
            device.now = 100;
            CHECK(zp_radio_reset(&radio, 100));
        } else {
            device.now = 2000; /* The new epoch compares greater than the old one. */
            CHECK(zp_radio_reset_new_clock(&radio, 2000));
        }
        const zp_radio_result aborted = result(&radio, active, ZP_RADIO_UNKNOWN,
            scenario == 0 ? ZP_RADIO_CLOCK_FAULT : ZP_RADIO_RESET);
        CHECK(!aborted.end_us && aborted.charged_us == 10 && !aborted.measured_us);
        const zp_radio_result prior = result(&radio, settled, ZP_RADIO_SENT, ZP_RADIO_COMPLETED);
        CHECK(!prior.end_us && prior.measured_us == 10 && prior.charged_us == 10);
        const uint64_t ready_at = device.now + config.bands[dual.band].window_us;
        const uint64_t next = submit(&radio, ZP_RADIO_MESHCORE, ZP_RADIO_DATA, 100, 6, 1, 0, 0);
        step(&radio, &device, ready_at - 1);
        CHECK(device.operation == FAKE_IDLE);
        if (scenario != 2)
            device.starts = 0; /* Trace timestamps before and after the jump are incomparable. */
        const size_t starts = device.starts;
        clear_and_send(&radio, &device, ready_at, 100);
        CHECK(device.starts == starts + 1);
        CHECK(result(&radio, next, ZP_RADIO_SENT, ZP_RADIO_COMPLETED).end_us == ready_at + 100);
        no_result(&radio);
    }
}

static void test_budget_bypass(void)
{
    zp_radio radio;
    fake device;
    init(&radio, &device, config, dual);
    uint64_t id = submit(&radio, ZP_RADIO_MESHCORE, ZP_RADIO_ADMIN, 70, 1, 1, 0, 0);
    clear_and_send(&radio, &device, 1000, 70);
    result(&radio, id, ZP_RADIO_SENT, ZP_RADIO_COMPLETED);

    const uint64_t long_id = submit(&radio, ZP_RADIO_AX25, ZP_RADIO_DATA, 80, 2, 2, 0, 0);
    for (uint64_t t = 1070; t <= 1080; t += 10) {
        id = submit(&radio, ZP_RADIO_MESHCORE, ZP_RADIO_DATA, 10, 3, 1, 0, 0);
        clear_and_send(&radio, &device, t, 10);
        result(&radio, id, ZP_RADIO_SENT, ZP_RADIO_COMPLETED);
    }
    const uint64_t short_id = submit(&radio, ZP_RADIO_MESHCORE, ZP_RADIO_DATA, 10, 4, 1, 0, 0);
    step(&radio, &device, 1100);
    CHECK(device.operation == FAKE_IDLE);
    step(&radio, &device, 2069);
    CHECK(device.operation == FAKE_IDLE);
    clear_and_send(&radio, &device, 2100, 80);
    result(&radio, long_id, ZP_RADIO_SENT, ZP_RADIO_COMPLETED);
    clear_and_send(&radio, &device, 2180, 10);
    result(&radio, short_id, ZP_RADIO_SENT, ZP_RADIO_COMPLETED);
    no_result(&radio);
}

static void test_deadline_control_under_budget_pressure(void)
{
    for (unsigned protocol = 0; protocol < ZP_RADIO_PROTOCOLS; ++protocol) {
        zp_radio radio;
        static fake device;
        init(&radio, &device, config, dual);
        const zp_radio_protocol data = (zp_radio_protocol)protocol;
        const zp_radio_protocol peer = (zp_radio_protocol)(1u - protocol);
        uint64_t id = submit(&radio, data, ZP_RADIO_DATA, 60, 1, 1, 0, 0);
        clear_and_send(&radio, &device, 1000, 60);
        result(&radio, id, ZP_RADIO_SENT, ZP_RADIO_COMPLETED);

        const uint64_t long_id = submit(&radio, data, ZP_RADIO_DATA, 80, 2, 1, 0, 0);
        /* Two ordinary control turns, then two fitting bypasses of the
         * waiting data frame once the normal control burst is exhausted.
         */
        for (uint64_t t = 1060; t < 1068; t += 2) {
            id = submit(&radio, peer, ZP_RADIO_CONTROL, 2, 3, 1, 0, 0);
            clear_and_send(&radio, &device, t, 2);
            result(&radio, id, ZP_RADIO_SENT, ZP_RADIO_COMPLETED);
        }
        const uint64_t too_long = submit(&radio, peer, ZP_RADIO_CONTROL, 33, 4, 3, 0, 1079);
        const uint64_t no_deadline = submit(&radio, peer, ZP_RADIO_CONTROL, 5, 5, 3, 0, 0);
        const uint64_t urgent_later = submit(&radio, data, ZP_RADIO_CONTROL, 6, 6, 2, 0, 1085);
        const uint64_t urgent_first = submit(&radio, peer, ZP_RADIO_CONTROL, 10, 7, 3, 0, 1081);
        clear_and_send(&radio, &device, 1070, 10);
        CHECK(device.trace[5].bytes[0] == 7); /* Earliest fitting deadline across both protocols. */
        result(&radio, urgent_first, ZP_RADIO_SENT, ZP_RADIO_COMPLETED);
        step(&radio, &device, 1080);
        result(&radio, too_long, ZP_RADIO_NOT_SENT, ZP_RADIO_DEADLINE);
        CHECK(device.operation == FAKE_IDLE); /* No second urgent bypass, despite enough airtime. */
        step(&radio, &device, 1085);
        result(&radio, urgent_later, ZP_RADIO_NOT_SENT, ZP_RADIO_DEADLINE);
        step(&radio, &device, 2059);
        CHECK(device.operation == FAKE_IDLE);
        clear_and_send(&radio, &device, 2100, 80);
        CHECK(device.trace[6].bytes[0] == 2);
        result(&radio, long_id, ZP_RADIO_SENT, ZP_RADIO_COMPLETED);
        clear_and_send(&radio, &device, 2180, 5);
        result(&radio, no_deadline, ZP_RADIO_SENT, ZP_RADIO_COMPLETED);
        no_result(&radio);
    }
}

static void test_cad_bounds_under_budget_pressure(void)
{
    for (unsigned protocol = 0; protocol < ZP_RADIO_PROTOCOLS; ++protocol) {
        for (unsigned has_upper = 0; has_upper < 2; ++has_upper) {
            zp_radio radio;
            static fake device;
            device = (fake){.start_delay = 2};
            zp_radio_driver bounded = driver;
            bounded.max_tx_start_latency_us = 2;
            bounded.min_cad_us = 3;
            bounded.max_cad_us = has_upper ? 5 : 0;
            CHECK(zp_radio_init(&radio, bounded, &device, config, dual, 0));
            const zp_radio_protocol data = (zp_radio_protocol)protocol;
            const zp_radio_protocol peer = (zp_radio_protocol)(1u - protocol);
            uint64_t id = submit(&radio, data, ZP_RADIO_DATA, 60, 1, 1, 0, 0);
            step(&radio, &device, 1000);
            event(&radio, &device, 1005, ZP_RADIO_CAD_CLEAR, 0, 0);
            event(&radio, &device, 1067, ZP_RADIO_TX_DONE, 1067, 60);
            result(&radio, id, ZP_RADIO_SENT, ZP_RADIO_COMPLETED);

            const uint64_t long_id = submit(&radio, data, ZP_RADIO_DATA, 80, 2, 1, 0, 0);
            for (uint64_t t = 1067; t < 1103; t += 9) {
                id = submit(&radio, peer, ZP_RADIO_CONTROL, 2, 3, 1, 0, 0);
                step(&radio, &device, t);
                event(&radio, &device, t + 5, ZP_RADIO_CAD_CLEAR, 0, 0);
                event(&radio, &device, t + 9, ZP_RADIO_TX_DONE, t + 9, 2);
                result(&radio, id, ZP_RADIO_SENT, ZP_RADIO_COMPLETED);
            }
            const uint64_t too_early = submit(&radio, peer, ZP_RADIO_CONTROL, 3, 4, 2, 0, 1125);
            uint64_t upper_edge = 0;
            if (has_upper)
                upper_edge = submit(&radio, peer, ZP_RADIO_CONTROL, 3, 5, 2, 0, 1127);
            step(&radio, &device, 1120);
            CHECK(device.cad_calls == 5 && device.operation == FAKE_IDLE);
            no_result(&radio);

            const uint64_t cad = has_upper ? 5 : 3;
            const uint64_t rf_start = 1120 + cad + 2;
            const uint64_t valid = submit(&radio, data, ZP_RADIO_CONTROL, 3, 6, 2, 0, rf_start + 1);
            step(&radio, &device, 1120);
            CHECK(device.cad_calls == 6 && device.operation == FAKE_CAD);
            event(&radio, &device, 1120 + cad, ZP_RADIO_CAD_CLEAR, 0, 0);
            CHECK(device.trace[5].bytes[0] == 6 && device.trace[5].start == rf_start);
            step(&radio, &device, 1125);
            result(&radio, too_early, ZP_RADIO_NOT_SENT, ZP_RADIO_DEADLINE);
            if (has_upper) {
                step(&radio, &device, 1127);
                result(&radio, upper_edge, ZP_RADIO_NOT_SENT, ZP_RADIO_DEADLINE);
            }
            event(&radio, &device, rf_start + 3, ZP_RADIO_TX_DONE, rf_start + 3, 3);
            result(&radio, valid, ZP_RADIO_SENT, ZP_RADIO_COMPLETED);

            const uint64_t extra = submit(&radio, peer, ZP_RADIO_CONTROL, 3, 7, 2, 0, 1150);
            step(&radio, &device, 1131);
            CHECK(device.cad_calls == 6 && device.operation == FAKE_IDLE);
            step(&radio, &device, 1150);
            result(&radio, extra, ZP_RADIO_NOT_SENT, ZP_RADIO_DEADLINE);
            step(&radio, &device, 2100);
            event(&radio, &device, 2105, ZP_RADIO_CAD_CLEAR, 0, 0);
            CHECK(device.trace[6].bytes[0] == 2);
            event(&radio, &device, 2187, ZP_RADIO_TX_DONE, 2187, 80);
            result(&radio, long_id, ZP_RADIO_SENT, ZP_RADIO_COMPLETED);
            no_result(&radio);
        }
    }
}

static void check_offline(zp_radio *radio, fake *device, uint64_t now)
{
    const uint8_t bytes[] = {1};
    const zp_radio_request request = {.protocol = ZP_RADIO_MESHCORE};
    uint64_t id = 0;
    const size_t cad = device->cad_calls;
    const size_t tx = device->tx_calls;
    CHECK(zp_radio_faulted(radio));
    CHECK(zp_radio_submit(radio, request, bytes, sizeof(bytes), &id) == ZP_RADIO_OFFLINE && !id);
    step(radio, device, now);
    CHECK(device->cad_calls == cad && device->tx_calls == tx);
}

static void test_configuration_faults(void)
{
    zp_radio radio;
    static fake device;
    device = (fake){.fail_config = true};
    CHECK(zp_radio_init(&radio, driver, &device, config, dual, 0));
    CHECK(device.config_calls == 1 && device.claimed);
    check_offline(&radio, &device, 1500);
    no_result(&radio);

    device.fail_config = false;
    device.stop_delay = 7;
    CHECK(zp_radio_reset(&radio, 1500));
    uint64_t id = submit(&radio, ZP_RADIO_MESHCORE, ZP_RADIO_DATA, 60, 1, 1, 0, 0);
    step(&radio, &device, 2506);
    CHECK(!device.cad_calls);
    clear_and_send(&radio, &device, 2507, 60);
    result(&radio, id, ZP_RADIO_SENT, ZP_RADIO_COMPLETED);

    id = submit(&radio, ZP_RADIO_AX25, ZP_RADIO_CONTROL, 15, 2, 2, 0, 0);
    device.fail_config = true;
    CHECK(!zp_radio_set_profile(&radio, 2567, other));
    CHECK(device.profile.id == other.id); /* The failed profile reached the hardware. */
    CHECK(result(&radio, id, ZP_RADIO_NOT_SENT, ZP_RADIO_DRIVER_FAULT).profile_id == dual.id);
    check_offline(&radio, &device, 2600);
    no_result(&radio);

    CHECK(!zp_radio_reset(&radio, 2600));
    check_offline(&radio, &device, 2700);
    device.fail_config = false;
    CHECK(zp_radio_reset(&radio, 2700));
    CHECK(device.profile.id == dual.id);
    id = submit(&radio, ZP_RADIO_AX25, ZP_RADIO_DATA, 90, 3, 1, 0, 0);
    step(&radio, &device, 3706);
    CHECK(device.cad_calls == 1);
    step(&radio, &device, 3707);
    event(&radio, &device, 3707, ZP_RADIO_CAD_CLEAR, 0, 0);
    const uint64_t queued = submit(&radio, ZP_RADIO_MESHCORE, ZP_RADIO_DATA, 100, 4, 2, 0, 0);
    device.fail_config = true;
    device.now = 3708;
    CHECK(!zp_radio_reset(&radio, 3708));
    result(&radio, queued, ZP_RADIO_NOT_SENT, ZP_RADIO_RESET);
    CHECK(result(&radio, id, ZP_RADIO_UNKNOWN, ZP_RADIO_RESET).charged_us == 90);
    check_offline(&radio, &device, 3800);
    no_result(&radio);

    device.fail_config = false;
    CHECK(zp_radio_reset(&radio, 3800));
    CHECK(zp_radio_set_profile(&radio, 3807, other));
    id = submit(&radio, ZP_RADIO_AX25, ZP_RADIO_CONTROL, 130, 5, 2, 0, 0);
    step(&radio, &device, 5006);
    CHECK(device.cad_calls == 2);
    clear_and_send(&radio, &device, 5007, 130);
    result(&radio, id, ZP_RADIO_SENT, ZP_RADIO_COMPLETED);
    no_result(&radio);
}

static void test_profile_and_reboot(void)
{
    zp_radio radio, replacement;
    fake device;
    init(&radio, &device, config, dual);
    uint64_t id = submit(&radio, ZP_RADIO_MESHCORE, ZP_RADIO_ADMIN, 100, 1, 1, 0, 0);
    clear_and_send(&radio, &device, 1000, 100);
    result(&radio, id, ZP_RADIO_SENT, ZP_RADIO_COMPLETED);

    CHECK(zp_radio_set_profile(&radio, 1100, other));
    id = submit(&radio, ZP_RADIO_AX25, ZP_RADIO_CONTROL, 130, 2, 1, 0, 0);
    step(&radio, &device, 1199);
    CHECK(device.cad_calls == 1);
    clear_and_send(&radio, &device, 1200, 130);
    result(&radio, id, ZP_RADIO_SENT, ZP_RADIO_COMPLETED);
    CHECK(zp_radio_set_profile(&radio, 1330, mesh));
    id = submit(&radio, ZP_RADIO_MESHCORE, ZP_RADIO_CONTROL, 100, 3, 1, 0, 0);
    step(&radio, &device, 2099);
    CHECK(device.cad_calls == 2);
    clear_and_send(&radio, &device, 2130, 100);
    result(&radio, id, ZP_RADIO_SENT, ZP_RADIO_COMPLETED);

    /* A fresh process loses the manager, including its IDs and ledger. A new
     * adapter claim is possible only after its old event source is discarded.
     */
    submit(&radio, ZP_RADIO_MESHCORE, ZP_RADIO_ADMIN, 1, 4, 1, 0, 0);
    step(&radio, &device, 3250);
    event(&radio, &device, 3250, ZP_RADIO_CAD_CLEAR, 0, 0);
    device.claimed = false;
    device.token = 0;
    device.now = 3251;
    CHECK(zp_radio_init(&replacement, driver, &device, config, mesh, 3251));
    id = submit(&replacement, ZP_RADIO_MESHCORE, ZP_RADIO_DATA, 100, 4, 1, 0, 0);
    const size_t cad_calls = device.cad_calls;
    step(&replacement, &device, 4250);
    CHECK(device.cad_calls == cad_calls);
    clear_and_send(&replacement, &device, 4251, 100);
    result(&replacement, id, ZP_RADIO_SENT, ZP_RADIO_COMPLETED);
}

static void test_mesh_only(void)
{
    zp_radio radio;
    static fake device;
    const zp_radio_config rules = {{{1000, 1000}, {0, 0}}, 7, 5, 5};
    for (size_t mode = 0; mode < 2; ++mode) {
        init(&radio, &device, rules, mode ? dual : mesh);
        size_t count = 0;
        for (size_t i = 0; i < sizeof(mesh_vectors) / sizeof(mesh_vectors[0]); ++i) {
            const struct mesh_vector *fixture = &mesh_vectors[i];
            if (fixture->reason != ZEPHPACKET_RX_OK)
                continue;
            const uint64_t start = (count + 1) * UINT64_C(2000);
            const zp_radio_request req = {.protocol = ZP_RADIO_MESHCORE, .earliest_us = start};
            uint64_t id;
            CHECK(zp_radio_submit(&radio, req, fixture->data, fixture->length, &id) == ZP_RADIO_ACCEPTED);
            step(&radio, &device, start - 1);
            CHECK(device.cad_calls == count);
            clear_and_send(&radio, &device, start, (uint32_t)fixture->length);
            CHECK(result(&radio, id, ZP_RADIO_SENT, ZP_RADIO_COMPLETED).end_us ==
                  start + fixture->length);
            const transmission *tx = &device.trace[count++];
            CHECK(tx->start == start && tx->length == fixture->length);
            CHECK(!memcmp(tx->bytes, fixture->data, fixture->length));
        }
        CHECK(count == 33);
    }
}

static void test_fairness(void)
{
    zp_radio radio;
    fake device;
    const zp_radio_config high_budget = {{{1000, 1000}, {1200, 1200}}, 7, 5, 5};
    init(&radio, &device, high_budget, dual);

    uint64_t ids[4];
    uint64_t last_start[4] = {1000, 1000, 1000, 1000};
    uint32_t airtime[4] = {0};
    const uint8_t reserves[4] = {2, 9, 1, 4};
    const uint8_t durations[4] = {2, 5, 1, 2};
    for (unsigned i = 0; i < 4; ++i)
        ids[i] = submit(&radio, (zp_radio_protocol)(i % 2), i < 2 ? ZP_RADIO_DATA : ZP_RADIO_CONTROL,
                        reserves[i], (uint8_t)i, 1, 0, 0);

    uint64_t now = 1000;
    uint64_t longest_gap = 0;
    unsigned streak = 0;
    for (unsigned op = 0; op < 200; ++op) {
        step(&radio, &device, now);
        CHECK(device.operation == FAKE_CAD);
        event(&radio, &device, now, ZP_RADIO_CAD_CLEAR, 0, 0);
        const unsigned flow = device.trace[op].bytes[0];
        CHECK(flow < 4);
        const uint64_t gap = now - last_start[flow];
        CHECK(gap <= 65);
        if (gap > longest_gap)
            longest_gap = gap;
        last_start[flow] = now;
        airtime[flow] += durations[flow];
        if (flow < 2)
            streak = 0;
        else
            CHECK(++streak <= 2);
        now += durations[flow];
        event(&radio, &device, now, ZP_RADIO_TX_DONE, now, durations[flow]);
        result(&radio, ids[flow], ZP_RADIO_SENT, ZP_RADIO_COMPLETED);
        ids[flow] = submit(&radio, (zp_radio_protocol)(flow % 2),
                           flow < 2 ? ZP_RADIO_DATA : ZP_RADIO_CONTROL,
                           reserves[flow], (uint8_t)flow, 1, 0, 0);
    }
    CHECK(labs((long)airtime[0] - (long)airtime[1]) <= 5);
    CHECK(labs((long)airtime[2] - (long)airtime[3]) <= 2);
    for (unsigned i = 0; i < 4; ++i)
        CHECK(now - last_start[i] <= 65);
    printf("fairness: longest observed inter-start wait %" PRIu64 " us in 200 sends\n",
           longest_gap);
}

/* Independent oracle: sum interval overlaps at every point where the slope of
 * the rolling total can change. No admission code, buckets or slot state.
 */
static uint64_t overlapping(const fake *device, uint8_t band, uint64_t right, uint32_t window)
{
    const uint64_t left = right > window ? right - window : 0;
    uint64_t total = 0;
    for (size_t i = 0; i < device->starts; ++i) {
        const transmission *tx = &device->trace[i];
        if (tx->band == band) {
            const uint64_t low = tx->start > left ? tx->start : left;
            const uint64_t high = tx->end < right ? tx->end : right;
            if (high > low)
                total += high - low;
        }
    }
    return total;
}

static void test_oracle(void)
{
    /* Each aligned 1000-us block contains 60 us, but a crossing window
     * contains both intervals. A fixed-window checker misses the violation.
     */
    static const fake sample = {
        .trace = {{.start = 940, .end = 1000}, {.start = 1000, .end = 1060}},
        .starts = 2,
    };
    CHECK(overlapping(&sample, 0, 1000, 1000) == 60);
    CHECK(overlapping(&sample, 0, 2000, 1000) == 60);
    CHECK(overlapping(&sample, 0, 1060, 1000) == 120);
}

static void check_windows(const fake *device, zp_radio_config rules)
{
    uint64_t maximum[ZP_RADIO_BANDS] = {0};
    for (size_t i = 0; i < device->starts; ++i) {
        const transmission tx = device->trace[i];
        const zp_radio_band band = rules.bands[tx.band];
        const uint64_t points[] = {tx.start, tx.end, tx.start + band.window_us,
                                   tx.end + band.window_us};
        for (size_t j = 0; j < sizeof(points) / sizeof(points[0]); ++j) {
            const uint64_t used = overlapping(device, tx.band, points[j], band.window_us);
            CHECK(used <= band.limit_us);
            if (used > maximum[tx.band])
                maximum[tx.band] = used;
        }
    }
    printf("oracle: %zu RF intervals, maximum %" PRIu64 "/%u and %" PRIu64 "/%u us\n",
           device->starts, maximum[0], rules.bands[0].limit_us,
           maximum[1], rules.bands[1].limit_us);
}

static uint32_t random_value(uint32_t *state)
{
    *state ^= *state << 13;
    *state ^= *state >> 17;
    *state ^= *state << 5;
    return *state;
}

static void test_mixed_rolling_windows(void)
{
    zp_radio radio;
    fake device;
    init(&radio, &device, config, dual);
    uint32_t seed = 0x2ad15eedu;
    /* 4 marked streams. A single slot per stream makes every start and every
     * completion directly identifiable, including when an owner disconnects.
     */
    uint64_t inflight[4] = {0};
    unsigned requests = 0, terminals = 0, unknown = 0, not_sent = 0, sent = 0;
    bool started[4096] = {0};
    uint64_t now = 0;
    /* Independent charge list: retain the full amount for one exact window
     * from settlement. A bucket implementation may defer beyond this bound.
     */
    struct settlement { uint64_t time; uint32_t charge; uint8_t band; };
    struct settlement history[4096];
    size_t settled = 0;

    for (unsigned tick = 0; tick < 6500; ++tick) {
        const uint32_t random = random_value(&seed);
        const unsigned flow = (random >> 8) % 4;
        now += 1u + (random % 5u);
        device.now = now;
        device.rx_busy = (random % 29 == 0);

        if (device.operation == FAKE_IDLE && tick % 911 == 0 && tick > 0) {
            CHECK(zp_radio_reset(&radio, now));
        } else if (device.operation == FAKE_IDLE && !device.rx_busy && tick % 127 == 0) {
            CHECK(zp_radio_set_profile(&radio, now, device.profile.band ? dual : other));
        } else if (device.operation == FAKE_TX && random % 19 == 0) {
            zp_radio_disconnect(&radio, now, device.trace[device.starts - 1].bytes[0] + 1u);
        } else if (device.operation == FAKE_TX) {
            const transmission tx = device.trace[device.starts - 1];
            if (now >= tx.end && tx.token % 7 != 0)
                event(&radio, &device, now, ZP_RADIO_TX_DONE, tx.end,
                      tx.token % 5 ? tx.reserved : 0);
            else
                step(&radio, &device, now);
        } else if (device.operation == FAKE_CAD && random % 7 == 0) {
            event(&radio, &device, now, ZP_RADIO_CAD_BUSY, 0, 0);
        } else if (device.operation == FAKE_CAD) {
            const size_t starts = device.starts;
            event(&radio, &device, now, ZP_RADIO_CAD_CLEAR, 0, 0);
            if (device.starts != starts) {
                const transmission tx = device.trace[starts];
                CHECK(tx.bytes[0] < 4);
                const uint64_t id = inflight[tx.bytes[0]];
                CHECK(id && id < sizeof(started) / sizeof(started[0]));
                CHECK(!started[id]);
                started[id] = true;
                uint64_t cost = tx.reserved;
                const zp_radio_band band = config.bands[tx.band];
                for (size_t i = 0; i < settled; ++i) {
                    if (history[i].band == tx.band && now - history[i].time < band.window_us)
                        cost += history[i].charge;
                }
                CHECK(cost <= band.limit_us);
            }
        } else {
            step(&radio, &device, now);
        }

        zp_radio_result report;
        while (zp_radio_take_result(&radio, &report)) {
            const unsigned origin = report.owner - 1u;
            CHECK(origin < 4 && inflight[origin] == report.id);
            inflight[origin] = 0;
            ++terminals;
            if (report.outcome == ZP_RADIO_NOT_SENT) {
                CHECK(!report.charged_us && !started[report.id]);
                ++not_sent;
            } else {
                CHECK(started[report.id]);
                CHECK(settled < sizeof(history) / sizeof(history[0]));
                history[settled++] = (struct settlement){
                    now, report.charged_us, (uint8_t)(report.profile_id == other.id)
                };
                if (report.outcome == ZP_RADIO_UNKNOWN) {
                    CHECK(report.charged_us == report.reserved_us && !report.end_us);
                    ++unknown;
                } else {
                    CHECK(report.end_us && report.end_us <= now);
                    ++sent;
                }
            }
        }
        if (!inflight[flow]) {
            const uint64_t id = submit(&radio, (zp_radio_protocol)(flow % 2),
                                       flow < 2 ? ZP_RADIO_DATA : ZP_RADIO_CONTROL,
                                       (uint8_t)(7 + (random >> 16) % 33), (uint8_t)flow,
                                       flow + 1u, now, now + 30u + (random >> 20) % 120u);
            inflight[flow] = id;
            ++requests;
        }
    }
    device.now = now;
    CHECK(zp_radio_reset(&radio, now));
    zp_radio_result report;
    while (zp_radio_take_result(&radio, &report)) {
        CHECK(inflight[report.owner - 1] == report.id);
        CHECK(report.reason == ZP_RADIO_RESET);
        inflight[report.owner - 1] = 0;
        ++terminals;
    }
    CHECK(terminals == requests && sent > 10 && unknown > 5 && not_sent > 20);
    printf("mixed seed 0x2ad15eed: %u accepted/results, %u sent, %u unknown, %u not sent before final reset\n",
           requests, sent, unknown, not_sent);
    check_windows(&device, config);
}

static struct zp_diag_record diagnostics[24];
static size_t diagnostic_count;

static void observe(const struct zp_diag_record *record)
{
    CHECK(diagnostic_count < sizeof(diagnostics) / sizeof(diagnostics[0]));
    diagnostics[diagnostic_count++] = *record;
}

static void test_diagnostic_job_correlation(void)
{
    zp_radio radio;
    fake device;
    init(&radio, &device, config, dual);
    zp_radio_set_diagnostics(&radio, observe);
    const uint64_t sent = submit(&radio, ZP_RADIO_MESHCORE, ZP_RADIO_DATA, 10, 0, 1, 0, 0);
    const uint64_t expired = submit(&radio, ZP_RADIO_AX25, ZP_RADIO_DATA, 10, 0, 2, 0, 100);
    step(&radio, &device, 1);
    step(&radio, &device, 2); /* No duplicate duty-wait record. */
    step(&radio, &device, 100);
    result(&radio, expired, ZP_RADIO_NOT_SENT, ZP_RADIO_DEADLINE);
    step(&radio, &device, 1000);
    event(&radio, &device, 1002, ZP_RADIO_CAD_CLEAR, 0, 0);
    event(&radio, &device, 1012, ZP_RADIO_TX_DONE, 1012, 10);
    result(&radio, sent, ZP_RADIO_SENT, ZP_RADIO_COMPLETED);
    no_result(&radio);

    const uint16_t kinds[] = {
        ZP_DIAG_QUEUED, ZP_DIAG_QUEUED, ZP_DIAG_DUTY_WAIT, ZP_DIAG_DUTY_WAIT,
        ZP_DIAG_DEADLINE, ZP_DIAG_NOT_SENT, ZP_DIAG_CAD_START, ZP_DIAG_CAD_CLEAR,
        ZP_DIAG_TX_HANDOFF, ZP_DIAG_TX_DONE,
    };
    const uint64_t ids[] = {sent, expired, sent, expired, expired, expired, sent, sent, sent, sent};
    CHECK(diagnostic_count == sizeof(kinds) / sizeof(kinds[0]));
    for (size_t i = 0; i < diagnostic_count; ++i) {
        CHECK(diagnostics[i].kind == kinds[i] && diagnostics[i].id == ids[i]);
        CHECK(diagnostics[i].token == (i < 6 ? 0 : device.token));
        CHECK(diagnostics[i].reserved_us == 10);
        CHECK(diagnostics[i].charged_us == (i == 9 ? 10 : 0));
        CHECK(!i || diagnostics[i - 1].time_us <= diagnostics[i].time_us);
    }
    CHECK(diagnostics[5].cause == ZP_RADIO_DEADLINE);
    CHECK(diagnostics[9].cause == ZP_RADIO_COMPLETED);
}

int main(void)
{
    test_chip_completion_requires_opt_in_and_no_deadline();
    test_diagnostic_job_correlation();
    test_lifecycle();
    test_queues();
    test_faults();
    test_busy_and_recovery();
    test_physical_start_deadline();
    test_irq_capture_cutoff();
    test_active_tx_settlement();
    test_uncertain_start_with_record();
    test_completion_after_executor_sample();
    test_stop_capture_order();
    test_uncertain_capture_followed_by_completion();
    test_irq_cutoff_at_clock_limit();
    test_clock_change_during_tx();
    test_budget_bypass();
    test_deadline_control_under_budget_pressure();
    test_cad_bounds_under_budget_pressure();
    test_configuration_faults();
    test_profile_and_reboot();
    test_mesh_only();
    test_fairness();
    test_oracle();
    test_mixed_rolling_windows();
    printf("radio storage: %zu bytes, slots: %zu bytes each\n",
           sizeof(zp_radio), sizeof(zp_radio_slot));
    return 0;
}
