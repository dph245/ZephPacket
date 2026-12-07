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

typedef struct {
    uint64_t start, end, token;
    uint32_t reserved;
    uint8_t band;
    uint8_t length;
    uint8_t bytes[ZP_RADIO_MAX_FRAME];
} transmission;

typedef struct {
    transmission trace[TRACE_MAX];
    size_t starts, tx_calls, cad_calls;
    uint64_t now, token;
    zp_radio_profile profile;
    zp_radio_start start_status;
    unsigned operation;
    bool claimed, rx_busy, fail_cad, fail_stop, fail_config;
    uint32_t stop_delay;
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
    if (device->fail_stop)
        return false;
    device->now += device->stop_delay;
    if (device->operation == FAKE_TX)
        end_rf(device, device->now);
    device->operation = FAKE_IDLE;
    *confirmed = device->now;
    return true;
}

static bool configure(void *context, zp_radio_profile profile)
{
    fake *device = context;
    CHECK(device->claimed && device->operation == FAKE_IDLE);
    if (device->fail_config)
        return false;
    device->profile = profile;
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
                               size_t length, uint32_t reserve)
{
    fake *device = context;
    CHECK(device->claimed && device->operation == FAKE_IDLE && device->token == token);
    CHECK(!device->rx_busy && device->profile.protocols && reserve == length);
    ++device->tx_calls;
    if (device->start_status == ZP_RADIO_START_NO_RF)
        return ZP_RADIO_START_NO_RF;
    CHECK(device->starts < TRACE_MAX);
    if (device->starts)
        CHECK(device->trace[device->starts - 1].end <= device->now);
    transmission *tx = &device->trace[device->starts++];
    *tx = (transmission){
        .start = device->now, .end = device->now + reserve, .token = token, .reserved = reserve,
        .band = device->profile.band, .length = (uint8_t)length,
    };
    memcpy(tx->bytes, frame, length);
    device->operation = FAKE_TX;
    return device->start_status;
}

static const zp_radio_driver driver = {claim, quiesce, configure, rx_busy,
                                       reserve_us, begin_cad, begin_tx};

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

static void event(zp_radio *radio, fake *device, uint64_t now, zp_radio_event_kind kind,
                  uint64_t end, uint32_t measured)
{
    device->now = now;
    if (kind == ZP_RADIO_CAD_CLEAR || kind == ZP_RADIO_CAD_BUSY) {
        CHECK(device->operation == FAKE_CAD);
        device->operation = FAKE_IDLE;
    } else if (kind == ZP_RADIO_TX_DONE || kind == ZP_RADIO_TX_NO_RF) {
        CHECK(device->operation == FAKE_TX);
        end_rf(device, end);
        device->operation = FAKE_IDLE;
    }
    const zp_radio_event received = {kind, device->token, end, measured};
    zp_radio_step(radio, now, &received);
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
    const zp_radio_event stale = {ZP_RADIO_CAD_CLEAR, old_token, 0, 0};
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
    const zp_radio_event duplicate = {ZP_RADIO_TX_DONE, device.token, 1024, 10};
    zp_radio_step(&radio, 1026, &duplicate);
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
    step(&radio, &device, 1054);
    CHECK(result(&radio, id, ZP_RADIO_UNKNOWN, ZP_RADIO_TX_TIMEOUT).charged_us == 30);
    const zp_radio_event late = {ZP_RADIO_TX_DONE, device.token, 1049, 30};
    zp_radio_step(&radio, 1055, &late);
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
    const zp_radio_event stale = {ZP_RADIO_TX_DONE, old_token, 1103, 1};
    zp_radio_step(&radio, 2103, &stale);
    CHECK(device.tx_calls == 1 && device.operation == FAKE_CAD);
    event(&radio, &device, 2104, ZP_RADIO_CAD_CLEAR, 0, 0);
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
        CHECK(count == 23);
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

int main(void)
{
    test_lifecycle();
    test_queues();
    test_faults();
    test_busy_and_recovery();
    test_budget_bypass();
    test_profile_and_reboot();
    test_mesh_only();
    test_fairness();
    test_oracle();
    test_mixed_rolling_windows();
    printf("radio storage: %zu bytes, slots: %zu bytes each\n",
           sizeof(zp_radio), sizeof(zp_radio_slot));
    return 0;
}
