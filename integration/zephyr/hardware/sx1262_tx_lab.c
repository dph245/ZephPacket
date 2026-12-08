/* SPDX-License-Identifier: MIT */
#include "sx1262_tx_lab.h"
#include "diagnostic.h"
#include "tx_events.h"
#include "zephpacket/classify.h"

#include <errno.h>
#include <string.h>
#include <zephyr/device.h>
#include <zephyr/drivers/hwinfo.h>
#include <zephyr/sys/byteorder.h>
#include <zephyr/sys/printk.h>

#define OBSERVATION_US UINT32_C(3600000000)

/* The SX1262 watchdog is 520 ms nominal. Reserve 600 ms including margin,
 * and distinguish the hardware command cutoff from the IRQ watchdog cutoff.
 * These are lab software bounds. They cannot provide an RF start deadline. */
enum {
    frame_length = 34, reserve = 600000, trigger_window = 100000,
    start_bound = 400000, irq_slack = 100000, cad_budget = 250000,
    minimum_completion_us = 470000, irq_tx_done = 0x0001, lab_owner = 1,
};

static const struct device *const chip = DEVICE_DT_GET(DT_NODELABEL(lora0));

enum lab_command { status_command, send_command };
K_MSGQ_DEFINE(lab_commands, sizeof(enum lab_command), 1, sizeof(enum lab_command));

bool zp_lab_console(const char *line)
{
    enum lab_command command;
    if (strcmp(line, "ZP-AX25-STATUS") == 0) {
        command = status_command;
    } else if (strcmp(line, "ZP-AX25-ONCE") == 0) {
        command = send_command;
    } else {
        return false;
    }
    if (k_msgq_put(&lab_commands, &command, K_NO_WAIT) != 0) {
        printk("ZP AX25 REFUSED command queue busy\n");
    }
    return true;
}

static struct {
    zp_radio manager;
    struct zp_tx_events events;
    struct k_spinlock capture_lock;
    k_tid_t executor;
    uint64_t armed_token;
    uint64_t trigger_cutoff;
    uint64_t triggered;
    uint64_t captured;
    uint64_t guard_end;
    uint32_t irq_word;
    zp_radio_event retired;
    zp_radio_event cad;
    bool session;
    bool ready;
    bool attempted;
} lab;

bool zp_lab_consume_trigger(const struct device *dev, const uint8_t *params, size_t length)
{
    if (dev != chip || k_current_get() != lab.executor || length != 3 ||
        sys_get_be24(params) != ZP_LAB_CHIP_TIMEOUT_MS * 64U) {
        return false;
    }
    const uint64_t upper_us = k_ticks_to_us_ceil64(k_uptime_ticks() + 1);
    k_spinlock_key_t key = k_spin_lock(&lab.capture_lock);
    const bool permit = lab.armed_token && !lab.triggered && upper_us < lab.trigger_cutoff;
    if (permit) {
        lab.triggered = zp_zephyr_now_us();
    }
    k_spin_unlock(&lab.capture_lock, key);
    return permit;
}

bool zp_lab_capture_tx(const struct device *dev)
{
    if (dev != chip) {
        return false;
    }
    k_spinlock_key_t key = k_spin_lock(&lab.capture_lock);
    const bool ours = lab.armed_token != 0;
    const bool first = ours && lab.triggered && !lab.captured;
    if (first) {
        lab.captured = zp_zephyr_now_us();
    }
    k_spin_unlock(&lab.capture_lock, key);
    if (first) {
        k_sem_give(&lab.events.wake);
    }
    return ours;
}

static bool claim(void *context)
{
    ARG_UNUSED(context);
    return k_current_get() == lab.executor;
}

static bool quiesce(void *context, uint64_t *observed_us)
{
    ARG_UNUSED(context);
    if (lab.session) {
        const bool standby = zp_hw_lab_standby(chip) == 0;
        const bool masked = zp_hw_lab_mask_dio(chip) == 0;
        const bool clear = masked && zp_hw_lab_clear(chip) == 0;
        lab.ready = lab.ready && standby && clear;
        *observed_us = zp_zephyr_now_us();
        return lab.ready;
    }
    if (zp_hw_lab_open(chip) < 0) {
        return false;
    }
    *observed_us = zp_zephyr_now_us();
    const bool resumed = zp_hw_lab_close(chip, true);
    if (resumed) {
        lab.guard_end = *observed_us + OBSERVATION_US;
    }
    return resumed;
}

static bool configure(void *context, zp_radio_profile profile)
{
    ARG_UNUSED(context);
    return profile.id == 1 && profile.band == 0 && profile.protocols == BIT(ZP_RADIO_AX25);
}

static bool rx_busy(void *context)
{
    ARG_UNUSED(context);
    /* The native open checks for RX activity and takes the radio mutex. */
    return !lab.session || !lab.ready;
}

static uint32_t reserve_us(void *context, size_t length)
{
    ARG_UNUSED(context);
    return length == frame_length ? reserve : 0;
}

static bool begin_cad(void *context, uint64_t token)
{
    ARG_UNUSED(context);
    const int rc = zp_hw_lab_cad(chip, cad_budget, zp_zephyr_now_us());
    if (rc < 0) {
        lab.ready = false;
    }
    lab.cad = (zp_radio_event){.token = token, .kind = rc < 0 ? ZP_RADIO_CAD_ERROR :
                                                     rc ? ZP_RADIO_CAD_BUSY : ZP_RADIO_CAD_CLEAR};
    return true;
}

static zp_radio_start begin_tx(void *context, uint64_t token, const uint8_t *frame,
                               size_t length, uint32_t reserved, uint64_t dispatch,
                               uint64_t deadline)
{
    ARG_UNUSED(context);
    /* This lab profile deliberately makes no claim about physical start time. */
    if (deadline || reserved != reserve || !lab.session || !lab.ready ||
        !zp_tx_arm(&lab.events, token, dispatch + start_bound + reserved + irq_slack)) {
        return ZP_RADIO_START_NO_RF;
    }
    k_spinlock_key_t key = k_spin_lock(&lab.capture_lock);
    lab.trigger_cutoff = dispatch + trigger_window;
    lab.armed_token = token;
    k_spin_unlock(&lab.capture_lock, key);
    const int rc = zp_hw_lab_start(chip, frame, length);
    if (rc < 0) {
        lab.ready = false;
        return ZP_RADIO_START_UNCERTAIN;
    }
    return ZP_RADIO_STARTED;
}

static bool close_tx(uint64_t token, bool clock_changed, uint64_t *observed_us,
                     zp_radio_event *event)
{
    if (!zp_tx_fence(&lab.events, token)) {
        *observed_us = zp_zephyr_now_us();
        return false;
    }
    k_spinlock_key_t key = k_spin_lock(&lab.capture_lock);
    lab.trigger_cutoff = 0;
    k_spin_unlock(&lab.capture_lock, key);

    /* Standby cannot erase IRQ evidence. Mask the line and synchronize the ISR
     * before taking the snapshot and before any destructive clear. */
    const bool standby = zp_hw_lab_standby(chip) == 0;
    const bool masked = zp_hw_lab_mask_dio(chip) == 0;
    key = k_spin_lock(&lab.capture_lock);
    const uint64_t edge = lab.captured;
    const uint64_t start = lab.triggered;
    lab.armed_token = 0;
    k_spin_unlock(&lab.capture_lock, key);
    const int read = zp_hw_lab_read_irq(chip, &lab.irq_word);
    if (!clock_changed && read == 0 && start && edge >= start &&
        edge - start >= minimum_completion_us && lab.irq_word == irq_tx_done) {
        const zp_radio_event proof = {.token = token, .captured_us = edge,
                                      .kind = ZP_RADIO_TX_CHIP_DONE};
        zp_tx_publish(&lab.events, &proof);
    }
    const bool retired = zp_tx_retire(&lab.events, token, clock_changed, observed_us, event);
    const bool clear = masked && retired && zp_hw_lab_clear(chip) == 0;
    lab.ready = lab.ready && standby && read == 0 && clear;
    return lab.ready;
}

static bool take_tx_event(void *context, uint64_t token, uint64_t through_us,
                          zp_radio_event *event)
{
    ARG_UNUSED(context);
    k_spinlock_key_t key = k_spin_lock(&lab.capture_lock);
    const uint64_t edge = lab.captured;
    k_spin_unlock(&lab.capture_lock, key);
    if (!edge || edge > through_us) {
        return false;
    }
    uint64_t observed_us;
    if (close_tx(token, false, &observed_us, &lab.retired) && lab.retired.token) {
        *event = lab.retired;
    } else {
        *event = (zp_radio_event){.token = token, .kind = ZP_RADIO_TX_UNCERTAIN,
                                  .captured_us = edge};
    }
    return true;
}

static bool stop_and_resolve(void *context, uint64_t token, bool clock_changed,
                             uint64_t *observed_us, zp_radio_event *event)
{
    ARG_UNUSED(context);
    if (!lab.armed_token) {
        *observed_us = zp_zephyr_now_us();
        if (!clock_changed && lab.retired.token == token) {
            *event = lab.retired;
        }
        return lab.ready;
    }
    return close_tx(token, clock_changed, observed_us, event);
}

static void run_frame(void)
{
    if (lab.attempted || !lab.guard_end || zp_zephyr_now_us() < lab.guard_end) {
        printk("ZP AX25 REFUSED guard_end=%llu attempted=%u\n",
               (unsigned long long)lab.guard_end, lab.attempted);
        return;
    }
    static const uint8_t payload[] = "HELLO ZEPHPACKET";
    const ax25_frame ui = {
        .addresses = {{.callsign = "ZPRX", .callsign_length = 4, .address_flag = true},
                      {.callsign = "ZPTEST", .callsign_length = 6}},
        .address_count = 2, .control = {.type = AX25_UI}, .pid = {0xf0}, .pid_length = 1,
        .information = payload, .information_length = sizeof(payload) - 1,
    };
    uint8_t frame[frame_length];
    size_t length;
    if (ax25_encode(&ui, frame, sizeof(frame), &length) != AX25_OK ||
        zephpacket_classify(frame, length, true).protocol != ZEPHPACKET_RX_AX25) {
        printk("ZP AX25 REFUSED encode\n");
        return;
    }
    if (zp_hw_lab_open(chip) != 0) {
        printk("ZP AX25 REFUSED RX or profile\n");
        return;
    }
    lab.attempted = true;
    lab.session = true;
    lab.ready = true;
    uint64_t id = 0;
    const zp_radio_request request = {.protocol = ZP_RADIO_AX25, .owner = lab_owner};
    zp_radio_step(&lab.manager, zp_zephyr_now_us(), NULL);
    const zp_radio_submit_status admitted = zp_radio_submit(&lab.manager, request, frame, length, &id);
    zp_radio_result result = {0};
    if (admitted == ZP_RADIO_ACCEPTED) {
        zp_radio_step(&lab.manager, zp_zephyr_now_us(), NULL);
        if (lab.cad.token) {
            zp_radio_step(&lab.manager, zp_zephyr_now_us(), &lab.cad);
        }
        if (!lab.armed_token) {
            /* An incomplete or busy CAD never causes a second attempt. */
            zp_radio_disconnect(&lab.manager, zp_zephyr_now_us(), lab_owner);
        }
        for (unsigned waits = 0; waits < 2 && !zp_radio_take_result(&lab.manager, &result); ++waits) {
            k_sem_take(&lab.events.wake, K_MSEC(1101));
            zp_radio_step(&lab.manager, zp_zephyr_now_us(), NULL);
        }
        if (!result.id && !zp_radio_take_result(&lab.manager, &result)) {
            zp_radio_reset(&lab.manager, zp_zephyr_now_us());
            zp_radio_take_result(&lab.manager, &result);
        }
    }
    const bool resumed = zp_hw_lab_close(chip, lab.ready);
    lab.session = false;
    printk("ZP AX25 RESULT id=%llu admission=%u outcome=%u reason=%u reserved_us=%u charged_us=%u measured_us=%u end_us=%llu irq=0x%04x captured_us=%llu rx_resumed=%u\n",
           (unsigned long long)id, admitted, result.outcome, result.reason, result.reserved_us,
           result.charged_us, result.measured_us, (unsigned long long)result.end_us, lab.irq_word,
           (unsigned long long)lab.captured, resumed);
}

static void lab_worker(void *arg1, void *arg2, void *arg3)
{
    ARG_UNUSED(arg1);
    ARG_UNUSED(arg2);
    ARG_UNUSED(arg3);
    static const uint8_t heltec1[] = {0xac, 0xa7, 0x04, 0x00, 0xd3, 0xb4};
    uint8_t id[sizeof(heltec1)];
    if (!device_is_ready(chip) ||
        hwinfo_get_device_id(id, sizeof(id)) != sizeof(id) || memcmp(id, heltec1, sizeof(id))) {
        printk("ZP AX25 LOCKED board identity\n");
        return;
    }
    lab.executor = k_current_get();
    zp_tx_events_init(&lab.events);
    const zp_radio_driver driver = {
        .claim = claim, .quiesce = quiesce, .configure = configure, .rx_busy = rx_busy,
        .reserve_us = reserve_us, .begin_cad = begin_cad, .max_cad_us = cad_budget,
        .begin_tx = begin_tx, .max_tx_start_latency_us = start_bound,
        .take_tx_event = take_tx_event, .stop_and_resolve = stop_and_resolve, .allow_chip_done = true,
    };
    const zp_radio_config config = {
        .bands = {{.window_us = OBSERVATION_US, .limit_us = reserve}},
        .cad_backoff_us = 100000, .cad_timeout_us = cad_budget, .tx_irq_slack_us = irq_slack,
    };
    const zp_radio_profile profile = {.id = 1, .protocols = BIT(ZP_RADIO_AX25)};
    if (!zp_radio_init(&lab.manager, driver, &lab, config, profile, zp_zephyr_now_us())) {
        return;
    }
    zp_radio_set_diagnostics(&lab.manager, zp_diag_record);
    if (lab.guard_end) {
        printk("ZP AX25 GUARD end_us=%llu\n", (unsigned long long)lab.guard_end);
    }
    for (;;) {
        enum lab_command command;
        if (k_msgq_get(&lab_commands, &command, lab.guard_end ? K_FOREVER : K_SECONDS(1)) == 0) {
            if (command == status_command) {
                printk("ZP AX25 STATUS now_us=%llu guard_end=%llu attempted=%u\n",
                       (unsigned long long)zp_zephyr_now_us(), (unsigned long long)lab.guard_end,
                       lab.attempted);
            } else if (command == send_command) {
                run_frame();
            }
        } else if (zp_radio_reset(&lab.manager, zp_zephyr_now_us())) {
            printk("ZP AX25 GUARD end_us=%llu\n", (unsigned long long)lab.guard_end);
        }
    }
}

K_THREAD_DEFINE(zp_ax25_lab, 6144, lab_worker, NULL, NULL, NULL, 7, 0, 1000);
