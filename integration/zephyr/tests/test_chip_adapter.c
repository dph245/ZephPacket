/* SPDX-License-Identifier: MIT */
#include <zephyr/ztest.h>
#include "active/adapter.h"
#include "rx_dispatch.h"

enum { start_us = 1000, air_us = 4000, slack_us = 2000, cad_us = 1000 };

struct model {
    struct zp_sim_adapter adapter;
    struct zp_sim_chip chip;
    zp_radio radio;
    uint64_t dispatch;
    uint64_t cad_started;
    uint32_t cad_command_delay_us;
    uint64_t end;
    uint64_t token;
    uint32_t irq;
    uint16_t dio_mask;
    const uint8_t *expected_frame;
    size_t expected_length;
    uint32_t airtime_us;
    unsigned tx_calls;
    unsigned standby_calls;
    bool quiet;
    bool standby;
    bool cad_only;
    bool fail_stop;
    bool fail_read;
    bool fail_mode;
    bool fail_clear;
    bool fail_clear_once;
    bool fail_route;
    bool fail_program;
    bool fail_cad_command;
    uint32_t clear_delay_us;
    bool fail_config;
    bool edge_in_stop;
    bool reset_status;
    enum zp_sim_trigger trigger;
};

static struct model m;
static void timer_edge(struct k_timer *timer);
K_TIMER_DEFINE(chip_irq, timer_edge, NULL);

static void terminal_edge(bool physical_end)
{
    m.irq = m.chip.type == ZP_SX1262 ? 0x0001u : 0x0004u;
    zassert_true(m.irq & m.dio_mask);
    m.standby = true;
    zassert_true(zp_sim_dio(&m.adapter, m.token, ZP_CHIP_TX, physical_end ? m.end : 0));
}

static bool standby_command(void)
{
    m.standby_calls++;
    if (m.edge_in_stop) {
        m.edge_in_stop = false;
        k_timer_start(&chip_irq, K_TICKS(1), K_NO_WAIT);
        k_sleep(K_TICKS(2));
    }
    if (m.fail_stop) {
        return false;
    }
    m.standby = true;
    return true;
}

static bool clear(void)
{
    zassert_false(m.adapter.capture_open, "destructive clear with live DIO capture");
    if (m.clear_delay_us) {
        k_sleep(K_TIMEOUT_ABS_US(zp_zephyr_now_us() + m.clear_delay_us));
        m.clear_delay_us = 0;
    }
    if (m.fail_clear || m.fail_clear_once) {
        m.fail_clear_once = false;
        return false;
    }
    m.irq = 0;
    return true;
}

static bool start_cad(void)
{
    zassert_true(m.adapter.capture_open);
    zassert_equal(m.dio_mask, m.chip.type == ZP_SX1262 ? 0x0380 : 0x0700);
    zassert_true(m.cad_only);
    m.cad_only = false;
    if (m.cad_command_delay_us) {
        k_sleep(K_TIMEOUT_ABS_US(zp_zephyr_now_us() + m.cad_command_delay_us));
    }
    m.cad_started = zp_zephyr_now_us();
    m.standby = false;
    return !m.fail_cad_command;
}

static bool sx_spi(const uint8_t *tx, uint8_t *rx, size_t count)
{
    zassert_not_null(tx);
    switch (tx[0]) {
    case 0x12:
        zassert_equal(count, 4);
        zassert_not_null(rx);
        const uint8_t bytes[] = {0, 0x2c, (uint8_t)(m.irq >> 8), (uint8_t)m.irq};
        zassert_mem_equal(tx + 1, (const uint8_t[3]){0}, 3);
        memcpy(rx, bytes, sizeof(bytes));
        return !m.fail_read;
    case 0xc0:
        zassert_equal(count, 2);
        zassert_equal(tx[1], 0);
        rx[1] = m.standby ? 0x2c : 0x6c;
        return !m.fail_mode;
    case 0x80:
        zassert_equal(count, 2);
        zassert_equal(tx[1], 0);
        return standby_command();
    case 0x08:
        zassert_equal(count, 9);
        zassert_false(m.adapter.capture_open);
        zassert_mem_equal(tx + 1, tx + 3, 2);
        zassert_mem_equal(tx + 5, (const uint8_t[4]){0}, 4);
        m.dio_mask = (uint16_t)((tx[1] << 8) | tx[2]);
        return !m.fail_route;
    case 0x02:
        zassert_equal(count, 3);
        zassert_equal(tx[1], 3);
        zassert_equal(tx[2], 255);
        return clear();
    case 0x88: {
        const uint8_t command[] = {0x88, 2, 25, 10, 0, 0, 0, 0};
        zassert_equal(count, sizeof(command));
        zassert_mem_equal(tx, command, sizeof(command));
        m.cad_only = true;
        return !m.fail_program;
    }
    case 0xc5:
        zassert_equal(count, 1);
        return start_cad();
    default:
        zassert_unreachable("unknown SX1262 SPI command");
        return false;
    }
}

static bool lr_spi(const uint8_t *tx, uint8_t *rx, size_t count)
{
    if (!tx) {
        zassert_equal(count, 6);
        const uint8_t status = (m.standby ? 0x02 : 0x0c) | (m.reset_status ? 0x20 : 0);
        const uint8_t bytes[] = {0x04, status, (uint8_t)(m.irq >> 24),
                                 (uint8_t)(m.irq >> 16), (uint8_t)(m.irq >> 8), (uint8_t)m.irq};
        memcpy(rx, bytes, sizeof(bytes));
        m.reset_status = false;
        return !m.fail_read;
    }
    zassert_true(count >= 2);
    if (tx[0] == 0x01 && tx[1] == 0x1c) {
        zassert_equal(count, 3);
        zassert_equal(tx[2], 0);
        return standby_command();
    }
    if (tx[0] == 0x01 && tx[1] == 0x13) {
        zassert_equal(count, 10);
        zassert_false(m.adapter.capture_open);
        zassert_mem_equal(tx + 2, (const uint8_t[2]){0}, 2);
        zassert_mem_equal(tx + 6, (const uint8_t[4]){0}, 4);
        m.dio_mask = (uint16_t)((tx[4] << 8) | tx[5]);
        return !m.fail_route;
    }
    if (tx[0] == 0x01 && tx[1] == 0x14) {
        const uint8_t command[] = {0x01, 0x14, 255, 255, 255, 255};
        zassert_equal(count, sizeof(command));
        zassert_mem_equal(tx, command, sizeof(command));
        return clear();
    }
    if (tx[0] == 0x02 && tx[1] == 0x0d) {
        const uint8_t command[] = {0x02, 0x0d, 4, 73, 10, 0, 0, 0, 0};
        zassert_equal(count, sizeof(command));
        zassert_mem_equal(tx, command, sizeof(command));
        m.cad_only = true;
        return !m.fail_program;
    }
    zassert_equal(count, 2);
    zassert_equal(tx[0], 0x02);
    zassert_equal(tx[1], 0x18);
    return start_cad();
}

static bool transfer(void *context, const uint8_t *tx, uint8_t *rx, size_t count)
{
    zassert_equal_ptr(context, &m);
    zassert_false(k_is_in_isr(), "SPI in ISR");
    zassert_equal_ptr(atomic_ptr_get(&m.chip.owner), &m.adapter);
    return m.chip.type == ZP_SX1262 ? sx_spi(tx, rx, count) : lr_spi(tx, rx, count);
}

static bool dio_low(void *context)
{
    zassert_equal_ptr(context, &m);
    return !m.irq;
}

static bool rf_quiet(void *context)
{
    zassert_equal_ptr(context, &m);
    return m.quiet;
}

static bool configure(void *context, zp_radio_profile profile, struct zp_cad_params *cad)
{
    zassert_equal_ptr(context, &m);
    zassert_false(m.adapter.capture_open);
    if (m.fail_config || profile.id != 1) {
        return false;
    }
    *cad = (struct zp_cad_params){.symbols = 4, .peak = m.chip.type == ZP_SX1262 ? 25 : 73, .minimum = 10};
    return true;
}

static enum zp_sim_trigger tx(void *context, uint64_t token, const uint8_t *frame,
                              size_t length, uint32_t airtime)
{
    zassert_equal_ptr(context, &m);
    zassert_true(m.adapter.capture_open);
    zassert_equal(length, m.expected_length);
    zassert_mem_equal(frame, m.expected_frame, length);
    zassert_equal(airtime, m.airtime_us);
    zassert_equal(m.dio_mask, m.chip.type == ZP_SX1262 ? 0x0201 : 0x0404);
    m.tx_calls++;
    m.token = token;
    m.dispatch = zp_zephyr_now_us();
    m.end = m.dispatch + m.airtime_us;
    m.standby = m.trigger == ZP_SIM_BLOCKED;
    return m.trigger;
}

static void setup_profile(enum zp_chip type, const uint8_t *expected_frame, size_t expected_length,
                          uint32_t airtime_us, zp_radio_band band, uint8_t protocols)
{
    memset(&m, 0, sizeof(m));
    m.expected_frame = expected_frame;
    m.expected_length = expected_length;
    m.airtime_us = airtime_us;
    m.chip = (struct zp_sim_chip){
        .type = type, .context = &m, .transfer = transfer, .dio_low = dio_low,
        .rf_quiet = rf_quiet, .configure = configure, .tx = tx,
    };
    m.quiet = true;
    m.trigger = ZP_SIM_STARTED;
    const struct zp_sim_bounds bounds = {
        .cad_min_us = 100, .cad_max_us = 500, .cad_timeout_us = cad_us,
        .start_us = start_us, .irq_slack_us = slack_us, .airtime_us = airtime_us,
    };
    const zp_radio_driver driver = zp_sim_adapter_init(&m.adapter, &m.chip, bounds);
    const zp_radio_config config = {
        .bands = {band},
        .cad_backoff_us = 500, .cad_timeout_us = cad_us, .tx_irq_slack_us = slack_us,
    };
    zassert_true(zp_radio_init(&m.radio, driver, &m.adapter, config,
                             (zp_radio_profile){.id = 1, .protocols = protocols}, zp_zephyr_now_us()));
    zassert_false(zp_radio_faulted(&m.radio));
}

static void setup(enum zp_chip type)
{
    static const uint8_t frame = 0x42;
    setup_profile(type, &frame, sizeof(frame), air_us, (zp_radio_band){8000, 7000},
                  BIT(ZP_RADIO_MESHCORE));
    k_sleep(K_MSEC(9));
}

static void submit(uint64_t deadline)
{
    const uint8_t frame = 0x42;
    uint64_t id;
    zp_radio_step(&m.radio, zp_zephyr_now_us(), NULL);
    zassert_equal(zp_radio_submit(&m.radio, (zp_radio_request){.deadline_us = deadline},
                                  &frame, sizeof(frame), &id), ZP_RADIO_ACCEPTED);
    zp_radio_step(&m.radio, zp_zephyr_now_us(), NULL);
}

static void capture_cad_edge(uint32_t irq)
{
    m.irq = irq;
    zassert_true(m.irq & m.dio_mask);
    m.standby = true;
    zassert_true(zp_sim_dio(&m.adapter, m.adapter.token, ZP_CHIP_CAD, 0));
}

static zp_radio_event take_cad(zp_radio_event_kind expected)
{
    zp_radio_event event;
    zassert_true(zp_sim_take_cad(&m.adapter, &event));
    zassert_equal(event.kind, expected);
    return event;
}

static void cad_edge(uint32_t irq, zp_radio_event_kind expected)
{
    k_sleep(K_TIMEOUT_ABS_US(m.cad_started + 100));
    capture_cad_edge(irq);
    const zp_radio_event event = take_cad(expected);
    zp_radio_step(&m.radio, zp_zephyr_now_us(), &event);
}

static uint32_t cad_done(void)
{
    return m.chip.type == ZP_SX1262 ? 0x0080 : 0x0100;
}

static void clear_cad(void)
{
    cad_edge(cad_done(), ZP_RADIO_CAD_CLEAR);
}

static void result(zp_radio_outcome outcome, zp_radio_reason reason, uint32_t charge, uint64_t end)
{
    zp_radio_result report;
    zassert_true(zp_radio_take_result(&m.radio, &report));
    zassert_equal(report.outcome, outcome);
    zassert_equal(report.reason, reason);
    zassert_equal(report.charged_us, charge);
    zassert_equal(report.end_us, end);
    zassert_false(zp_radio_take_result(&m.radio, &report));
}

static void finish_tx(void)
{
    zassert_equal(m.tx_calls, 1);
    k_sleep(K_TIMEOUT_ABS_US(m.end));
    terminal_edge(true);
    zp_radio_step(&m.radio, zp_zephyr_now_us(), NULL);
    result(ZP_RADIO_SENT, ZP_RADIO_COMPLETED, air_us, m.end);
}

static void timer_edge(struct k_timer *timer)
{
    ARG_UNUSED(timer);
    zassert_true(k_is_in_isr());
    terminal_edge(true);
}

ZTEST(chip_adapter, test_sx1262_ax25_ui_and_shared_airtime)
{
    /* Independent bytes from tools/ax25_ui_payload.py with its default addresses. */
    static const uint8_t wire[] = {
        0xb4, 0xa0, 0xa4, 0xb0, 0x40, 0x40, 0xe0, 0xb4, 0xa0, 0xa8, 0x8a, 0xa6,
        0xa8, 0x61, 0x03, 0xf0, 0x48, 0x45, 0x4c, 0x4c, 0x4f, 0x20, 0x5a, 0x45,
        0x50, 0x48, 0x50, 0x41, 0x43, 0x4b, 0x45, 0x54, 0xb6, 0x07,
    };
    static const uint8_t mesh[] = {0x3e, 0x00, 'R', 'X'};
    static const uint8_t text[] = "HELLO ZEPHPACKET";
    const ax25_frame ui = {
        .addresses = {{.callsign = "ZPRX", .callsign_length = 4, .address_flag = true},
                      {.callsign = "ZPTEST", .callsign_length = 6}},
        .address_count = 2, .control = {.type = AX25_UI}, .pid = {0xf0}, .pid_length = 1,
        .information = text, .information_length = sizeof(text) - 1,
    };
    uint8_t frame[sizeof(wire)];
    size_t length;
    zassert_equal(ax25_encode(&ui, frame, sizeof(frame), &length), AX25_OK);
    zassert_equal(length, sizeof(wire));
    zassert_mem_equal(frame, wire, length);

    /* LoRa airtime for 34 bytes at BW62.5/SF8/CR4/8 with 32 preamble symbols. */
    const uint32_t ui_airtime_us = 476160;
    const zp_radio_band band = {.window_us = 1000000, .limit_us = 600000};
    setup_profile(ZP_SX1262, wire, sizeof(wire), ui_airtime_us, band,
                  BIT(ZP_RADIO_MESHCORE) | BIT(ZP_RADIO_AX25));
    k_sleep(K_USEC(band.window_us + 1000));
    zp_radio_step(&m.radio, zp_zephyr_now_us(), NULL);
    uint64_t id;
    zassert_equal(zp_radio_submit(&m.radio, (zp_radio_request){.protocol = ZP_RADIO_AX25},
                                  frame, length, &id), ZP_RADIO_ACCEPTED);
    zp_radio_step(&m.radio, zp_zephyr_now_us(), NULL);
    zassert_equal(m.tx_calls, 0);
    clear_cad();
    zassert_equal(m.tx_calls, 1);
    k_sleep(K_TIMEOUT_ABS_US(m.end));
    terminal_edge(true);
    zp_radio_step(&m.radio, zp_zephyr_now_us(), NULL);
    zp_radio_result report;
    zassert_true(zp_radio_take_result(&m.radio, &report));
    zassert_equal(report.id, id);
    zassert_equal(report.protocol, ZP_RADIO_AX25);
    zassert_equal(report.outcome, ZP_RADIO_SENT);
    zassert_equal(report.reason, ZP_RADIO_COMPLETED);
    zassert_equal(report.end_us, m.end);
    zassert_equal(report.reserved_us, ui_airtime_us);
    zassert_equal(report.charged_us, ui_airtime_us);
    zassert_false(zp_radio_take_result(&m.radio, &report));

    /* The model reserves the same upper bound for both protocols. The first
     * charge leaves too little room for the second request in this window. */
    zassert_equal(zp_radio_submit(&m.radio, (zp_radio_request){.protocol = ZP_RADIO_MESHCORE},
                                  mesh, sizeof(mesh), &id), ZP_RADIO_ACCEPTED);
    zp_radio_step(&m.radio, zp_zephyr_now_us(), NULL);
    zassert_false(m.adapter.capture_open);
    zassert_equal(m.tx_calls, 1);

    uint8_t received[sizeof(mesh)];
    const zephpacket_rx_classification rx = zp_rx_dispatch(mesh, sizeof(mesh), true,
                                                          received, sizeof(received));
    zassert_equal(rx.protocol, ZEPHPACKET_RX_MESHCORE);
    zassert_mem_equal(received, mesh, sizeof(mesh));
}

ZTEST(chip_adapter, test_boundary_and_missing_irq)
{
    for (enum zp_chip chip = ZP_SX1262; chip <= ZP_LR1110; chip++) {
        for (int irq = -1; irq <= 1; irq++) {
            setup(chip);
            submit(0);
            clear_cad();
            zassert_equal(m.tx_calls, 1);
            zassert_false(zp_sim_dio(&m.adapter, m.token, ZP_CHIP_CAD, 0));
            const uint64_t cutoff = m.adapter.cutoff;
            k_sem_reset(&m.adapter.events.wake);
            if (irq >= 0) {
                k_timer_start(&chip_irq, K_TIMEOUT_ABS_US(cutoff + (uint64_t)irq * 100), K_NO_WAIT);
            }
            k_sleep(K_TIMEOUT_ABS_US(cutoff));
            zassert_equal(zp_zephyr_now_us(), cutoff);
            if (irq != 0) {
                zp_radio_step(&m.radio, zp_zephyr_now_us(), NULL);
                zp_radio_result pending;
                zassert_false(zp_radio_take_result(&m.radio, &pending));
            }
            if (irq == 0) {
                zassert_ok(k_sem_take(&m.adapter.events.wake, K_MSEC(50)));
            }
            zassert_ok(k_sem_take(&m.adapter.events.wake, K_MSEC(50)));
            zassert_true(zp_zephyr_now_us() > cutoff);
            zp_radio_step(&m.radio, zp_zephyr_now_us(), NULL);
            if (irq == 0) {
                result(ZP_RADIO_SENT, ZP_RADIO_COMPLETED, air_us, m.end);
            } else {
                result(ZP_RADIO_UNKNOWN, ZP_RADIO_TX_TIMEOUT, air_us, 0);
            }
            zassert_false(zp_sim_dio(&m.adapter, m.token, ZP_CHIP_TX, m.end));
        }
    }
}

ZTEST(chip_adapter, test_stop_race_and_fault_injection)
{
    for (enum zp_chip chip = ZP_SX1262; chip <= ZP_LR1110; chip++) {
        for (int mode = 0; mode < 7; mode++) {
            setup(chip);
            submit(0);
            clear_cad();
            k_sleep(K_TIMEOUT_ABS_US(m.end));
            m.edge_in_stop = mode == 0 || mode == 1;
            m.fail_stop = mode == 1;
            m.quiet = mode != 2;
            m.fail_read = mode == 3;
            m.reset_status = mode == 4 && chip == ZP_LR1110;
            m.fail_mode = mode == 4 && chip == ZP_SX1262;
            if (!m.edge_in_stop) {
                terminal_edge(mode != 5);
                if (mode == 6) {
                    m.irq |= chip == ZP_SX1262 ? 0x0200u : 0x0400u;
                }
            }
            zp_radio_disconnect(&m.radio, zp_zephyr_now_us(), 0);
            if (mode <= 2 || (mode == 4 && chip == ZP_SX1262)) {
                result(ZP_RADIO_SENT, ZP_RADIO_COMPLETED, air_us, m.end);
            } else {
                result(ZP_RADIO_UNKNOWN, ZP_RADIO_DISCONNECTED, air_us, 0);
            }
            zassert_equal(zp_radio_faulted(&m.radio), mode >= 1 && mode <= 4);
            zassert_false(m.adapter.capture_open);
        }
    }
}

ZTEST(chip_adapter, test_reject_before_trigger_and_uncertain_handoff)
{
    for (enum zp_chip chip = ZP_SX1262; chip <= ZP_LR1110; chip++) {
        setup(chip);
        m.trigger = ZP_SIM_BLOCKED;
        submit(0);
        clear_cad();
        result(ZP_RADIO_NOT_SENT, ZP_RADIO_TX_FAILED, 0, 0);
        zassert_equal(m.tx_calls, 1); /* Tried the handoff, model blocked RF synchronously. */
        const uint64_t retired = m.token;
        m.trigger = ZP_SIM_UNCERTAIN;
        submit(0);
        zassert_false(zp_sim_dio(&m.adapter, retired, ZP_CHIP_TX, 0));
        clear_cad();
        result(ZP_RADIO_UNKNOWN, ZP_RADIO_TX_FAILED, air_us, 0);

        /* The failing transfer is before the synthetic RF handoff. */
        setup(chip);
        submit(0);
        m.fail_clear = true;
        clear_cad();
        result(ZP_RADIO_NOT_SENT, ZP_RADIO_TX_FAILED, 0, 0);
        zassert_equal(m.tx_calls, 0);
        zassert_true(zp_radio_faulted(&m.radio));
    }
}

ZTEST(chip_adapter, test_cad_busy_timeout_and_exclusive_start)
{
    for (enum zp_chip chip = ZP_SX1262; chip <= ZP_LR1110; chip++) {
        setup(chip);
        /* The manager normally filters this deadline first; invoke the
         * adapter guard directly at equality too. */
        const uint8_t frame = 0x42;
        const uint64_t now = zp_zephyr_now_us();
        zassert_equal(m.radio.driver.begin_tx(&m.adapter, 42, &frame, sizeof(frame),
                                             air_us, now, now + start_us),
                      ZP_RADIO_START_UNCERTAIN);
        uint64_t observed;
        zp_radio_event proof;
        zassert_true(m.radio.driver.stop_and_resolve(&m.adapter, 42, false, &observed, &proof));
        zassert_equal(proof.kind, ZP_RADIO_TX_DEADLINE);
        zassert_equal(m.tx_calls, 0);

        const uint64_t dispatch = zp_zephyr_now_us();
        m.clear_delay_us = start_us + 100;
        zassert_equal(m.radio.driver.begin_tx(&m.adapter, 43, &frame, sizeof(frame),
                                             air_us, dispatch, dispatch + start_us + 100),
                      ZP_RADIO_START_UNCERTAIN);
        zassert_true(m.radio.driver.stop_and_resolve(&m.adapter, 43, false, &observed, &proof));
        zassert_equal(proof.kind, ZP_RADIO_TX_DEADLINE);
        zassert_equal(m.tx_calls, 0);

        const uint64_t allowed = zp_zephyr_now_us();
        zassert_equal(m.radio.driver.begin_tx(&m.adapter, 44, &frame, sizeof(frame),
                                             air_us, allowed, allowed + start_us + 1),
                      ZP_RADIO_STARTED);
        zassert_equal(m.tx_calls, 1);
        k_sleep(K_TIMEOUT_ABS_US(m.end));
        terminal_edge(true);
        zassert_true(m.radio.driver.take_tx_event(&m.adapter, 44, zp_zephyr_now_us(), &proof));
        zassert_equal(proof.kind, ZP_RADIO_TX_DONE);
        zassert_equal(proof.end_us, m.end);
        m.tx_calls = 0;

        submit(0);
        k_sleep(K_USEC(600));
        cad_edge(chip == ZP_SX1262 ? 0x0080 : 0x0100, ZP_RADIO_CAD_ERROR);
        result(ZP_RADIO_NOT_SENT, ZP_RADIO_CAD_FAILED, 0, 0);
        zassert_equal(m.tx_calls, 0);

        submit(0);
        cad_edge(chip == ZP_SX1262 ? 0x0180 : 0x0300, ZP_RADIO_CAD_BUSY);
        zassert_equal(m.tx_calls, 0);
        k_sleep(K_USEC(500));
        zp_radio_step(&m.radio, zp_zephyr_now_us(), NULL);
        k_sleep(K_USEC(cad_us));
        zp_radio_step(&m.radio, zp_zephyr_now_us(), NULL);
        result(ZP_RADIO_NOT_SENT, ZP_RADIO_CAD_TIMEOUT, 0, 0);
        zassert_equal(m.tx_calls, 0);
    }
}

ZTEST(chip_adapter, test_tx_preparation_failure_across_deadline)
{
    const uint32_t delays[] = {7200, 7000, 6900, 200};
    for (enum zp_chip chip = ZP_SX1262; chip <= ZP_LR1110; chip++) {
        for (size_t i = 0; i < ARRAY_SIZE(delays); ++i) {
            for (int quiet = 0; quiet <= 1; ++quiet) {
                setup(chip);
                const uint64_t tx_dispatch = zp_zephyr_now_us() + 100;
                submit(tx_dispatch + 7000);
                const unsigned stops = m.standby_calls;
                m.clear_delay_us = delays[i];
                m.fail_clear_once = true;
                /* CAD must finish on a quiet chip. Remove its quiet witness
                 * only during TX preparation, after the CAD result. */
                k_sleep(K_TIMEOUT_ABS_US(tx_dispatch));
                capture_cad_edge(cad_done());
                const zp_radio_event event = take_cad(ZP_RADIO_CAD_CLEAR);
                m.quiet = quiet;
                zp_radio_step(&m.radio, zp_zephyr_now_us(), &event);
                result(ZP_RADIO_NOT_SENT, ZP_RADIO_TX_FAILED, 0, 0);
                zassert_equal(zp_zephyr_now_us(), tx_dispatch + delays[i]);
                zassert_equal(m.tx_calls, 0);
                zassert_equal(m.standby_calls, stops + 1);
                zassert_equal(zp_radio_faulted(&m.radio), !quiet);
                zassert_equal(m.adapter.ready, quiet);
                zassert_false(m.adapter.capture_open);
                zassert_equal(m.adapter.token, 0);
                if (quiet) {
                    submit(0);
                    clear_cad();
                    finish_tx();
                    continue;
                }

                const uint8_t frame = 0x42;
                uint64_t id;
                zassert_equal(zp_radio_submit(&m.radio, (zp_radio_request){0}, &frame, 1, &id),
                              ZP_RADIO_OFFLINE);
                zassert_false(zp_radio_reset(&m.radio, zp_zephyr_now_us()));
                zassert_equal(m.tx_calls, 0);
                m.quiet = true;
                zassert_true(zp_radio_reset(&m.radio, zp_zephyr_now_us()));
                submit(0);
                zassert_equal(m.adapter.token, 0);
                k_sleep(K_MSEC(9));
                zp_radio_step(&m.radio, zp_zephyr_now_us(), NULL);
                clear_cad();
                finish_tx();
            }
        }
    }
}

ZTEST(chip_adapter, test_other_preparation_failures)
{
    for (enum zp_chip chip = ZP_SX1262; chip <= ZP_LR1110; chip++) {
        for (unsigned phase = 0; phase < 5; ++phase) {
            setup(chip);
            const unsigned stops = m.standby_calls;
            m.fail_program = phase == 0;
            m.fail_clear_once = phase == 1;
            m.fail_route = phase == 2;
            m.fail_cad_command = phase == 3;
            submit(0);
            if (phase == 4) {
                m.fail_route = true;
                clear_cad();
            }
            result(ZP_RADIO_NOT_SENT, phase == 4 ? ZP_RADIO_TX_FAILED : ZP_RADIO_CAD_FAILED, 0, 0);
            zassert_equal(m.standby_calls, stops + 1);
            zassert_equal(m.tx_calls, 0);
            zassert_true(m.adapter.ready);
            zassert_false(m.adapter.capture_open);
        }
    }
}

ZTEST(chip_adapter, test_cad_start_relative_timing)
{
    const struct {
        uint32_t preparation_us;
        uint32_t command_us;
        uint32_t irq_after_start_us;
        uint32_t minimum_us;
        uint32_t tx_margin_us;
        zp_radio_event_kind expected;
        uint32_t executor_delay_us;
    } cases[] = {
        {300, 0, 0, 100, 1600, ZP_RADIO_CAD_ERROR, 0}, /* Review reproduction. */
        {0, 0, 0, 100, 1600, ZP_RADIO_CAD_ERROR, 0},
        {0, 0, 100, 100, 1600, ZP_RADIO_CAD_CLEAR, 0},
        {100, 0, 100, 100, 1600, ZP_RADIO_CAD_CLEAR, 0},
        {300, 100, 0, 100, 1600, ZP_RADIO_CAD_ERROR, 0},
        {300, 0, 200, 100, 1600, ZP_RADIO_CAD_CLEAR, 0}, /* At executor upper bound. */
        {300, 0, 300, 100, 1600, ZP_RADIO_CAD_ERROR, 0},
        {100, 0, 100, 200, 1600, ZP_RADIO_CAD_ERROR, 0},
        {100, 0, 200, 200, 1600, ZP_RADIO_CAD_CLEAR, 0},
        {100, 0, 300, 200, 1600, ZP_RADIO_CAD_CLEAR, 0},
        {300, 0, 200, 100, 1600, ZP_RADIO_CAD_ERROR, 100}, /* Executor too late. */
        {400, 0, 100, 100, 1500, ZP_RADIO_CAD_CLEAR, 0}, /* Exclusive deadline. */
        {400, 0, 100, 100, 1501, ZP_RADIO_CAD_CLEAR, 0},
    };
    for (enum zp_chip chip = ZP_SX1262; chip <= ZP_LR1110; chip++) {
        for (size_t i = 0; i < ARRAY_SIZE(cases); ++i) {
            setup(chip);
            const uint64_t dispatch = zp_zephyr_now_us();
            m.adapter.bounds.cad_min_us = cases[i].minimum_us;
            m.radio.driver.min_cad_us = cases[i].minimum_us;
            m.clear_delay_us = cases[i].preparation_us;
            m.cad_command_delay_us = cases[i].command_us;
            submit(dispatch + cases[i].tx_margin_us);
            zassert_equal(m.cad_started, dispatch + cases[i].preparation_us + cases[i].command_us);
            if (cases[i].irq_after_start_us) {
                k_sleep(K_TIMEOUT_ABS_US(m.cad_started + cases[i].irq_after_start_us));
            }
            capture_cad_edge(cad_done());
            if (cases[i].executor_delay_us) {
                k_sleep(K_TIMEOUT_ABS_US(zp_zephyr_now_us() + cases[i].executor_delay_us));
            }
            const zp_radio_event event = take_cad(cases[i].expected);
            zp_radio_step(&m.radio, zp_zephyr_now_us(), &event);
            if (cases[i].expected == ZP_RADIO_CAD_ERROR) {
                result(ZP_RADIO_NOT_SENT, ZP_RADIO_CAD_FAILED, 0, 0);
                zassert_equal(m.tx_calls, 0);
            } else if (cases[i].tx_margin_us == 1500) {
                result(ZP_RADIO_NOT_SENT, ZP_RADIO_DEADLINE, 0, 0);
                zassert_equal(m.tx_calls, 0);
            } else {
                finish_tx();
            }
        }
    }
}

ZTEST(chip_adapter, test_owner_and_config_fault_require_restart_guard)
{
    for (enum zp_chip chip = ZP_SX1262; chip <= ZP_LR1110; chip++) {
        setup(chip);
        struct zp_sim_adapter second;
        const zp_radio_driver driver = zp_sim_adapter_init(&second, &m.chip, m.adapter.bounds);
        zassert_false(driver.claim(&second));
        zassert_false(driver.configure(&second, (zp_radio_profile){.id = 1}));
        submit(0);
        zassert_false(driver.configure(&m.adapter, (zp_radio_profile){.id = 1}));
        clear_cad();
        k_sleep(K_TIMEOUT_ABS_US(m.end));
        terminal_edge(true);
        zassert_true(zp_radio_reset_new_clock(&m.radio, zp_zephyr_now_us()));
        result(ZP_RADIO_UNKNOWN, ZP_RADIO_RESET, air_us, 0);

        m.fail_config = true;
        const zp_radio_profile profile = {.id = 2, .protocols = 1};
        zassert_false(zp_radio_set_profile(&m.radio, zp_zephyr_now_us(), profile));
        zassert_true(zp_radio_faulted(&m.radio));
        m.fail_config = false;
        zassert_true(zp_radio_reset(&m.radio, zp_zephyr_now_us()));
        const unsigned starts = m.tx_calls;
        submit(0);
        zassert_equal(m.tx_calls, starts);
        zassert_equal(m.adapter.token, 0, "restart guard must keep CAD idle");
    }
}

ZTEST_SUITE(chip_adapter, NULL, NULL, NULL, NULL, NULL);
