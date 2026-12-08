/* SPDX-License-Identifier: MIT */
#include "acceptance.h"
#include "diagnostic.h"
#include "sx1262_p1.h"
#include "zephpacket/ax25.h"

#include <stdio.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/crc.h>

LOG_MODULE_REGISTER(zp_acceptance, LOG_LEVEL_INF);

static void print_address(const ax25_address *address, char *out, size_t capacity)
{
    snprintf(out, capacity, "%.*s-%u", address->callsign_length, address->callsign,
             (unsigned)address->ssid);
}

void zp_acceptance_ax25(const uint8_t *data, size_t length,
                        const struct zp_rx_observation *observation)
{
    static const char *const types[] = {
        [AX25_I] = "I", [AX25_RR] = "RR", [AX25_RNR] = "RNR", [AX25_REJ] = "REJ",
        [AX25_UI] = "UI", [AX25_SABM] = "SABM", [AX25_DISC] = "DISC", [AX25_DM] = "DM",
        [AX25_UA] = "UA", [AX25_TEST] = "TEST",
    };
    ax25_frame frame;

    if (!observation || ax25_decode(data, length, &frame) != AX25_OK) {
        return;
    }
    char destination[AX25_CALLSIGN_SIZE + 4];
    char source[sizeof(destination)];
    /* A maximum-length call plus SSID, H marker and comma. */
    char path[AX25_MAX_VIA * (AX25_CALLSIGN_SIZE + 5) + 1] = "-";
    char pid[5] = "-";
    print_address(&frame.addresses[0], destination, sizeof(destination));
    print_address(&frame.addresses[1], source, sizeof(source));
    size_t used = 0;
    for (unsigned index = 2; index < frame.address_count; ++index) {
        char via[sizeof(destination)];
        print_address(&frame.addresses[index], via, sizeof(via));
        used += snprintf(path + used, sizeof(path) - used, "%s%s%s", index == 2 ? "" : ",",
                         via, frame.addresses[index].address_flag ? "*" : "");
    }
    if (frame.pid_length != 0) {
        snprintf(pid, sizeof(pid), "%02x", (unsigned)frame.pid[0]);
    }
    if (frame.pid_length == 2) {
        snprintf(pid + 2, sizeof(pid) - 2, "%02x", (unsigned)frame.pid[1]);
    }
    LOG_INF("AX25 uptime_ms=%lld src=%s dst=%s via=%s type=%s pid=%s phy_crc=ok fcs=ok rssi_dbm=%d snr_x4_db=%d info_len=%u wire_len=%u crc32=%08x",
            (long long)observation->uptime_ms, source, destination, path, types[frame.control.type],
            pid, (int)observation->rssi_dbm, (int)observation->snr_x4,
            (unsigned)frame.information_length, (unsigned)length,
            (unsigned)crc32_ieee(data, length));
    if (frame.information_length != 0) {
        LOG_HEXDUMP_INF(frame.information, frame.information_length, "AX25 info (hex/ASCII)");
    }
}

void zp_acceptance_bad_ax25_fcs(const uint8_t *data, size_t length,
                                const struct zp_rx_observation *observation)
{
    if (observation) {
        LOG_INF("AX25 drop uptime_ms=%lld phy_crc=ok fcs=bad wire_len=%u crc32=%08x",
                (long long)observation->uptime_ms, (unsigned)length,
                (unsigned)crc32_ieee(data, length));
    }
}

static void export_radio(struct k_work *work)
{
    static uint32_t reported_lost;
    struct zp_diag_record record;
    struct zp_diag_counters totals;

#ifdef ZP_SX1262_P1
    if (zp_p1_export()) {
        k_work_reschedule(k_work_delayable_from_work(work), K_MSEC(500));
        return;
    }
#endif
    for (unsigned remaining = 8; remaining != 0 && zp_diag_pop(&record); --remaining) {
        LOG_INF("RADIO us=%llu kind=%u op=%u id=%llu token=%llu cause=%d reserve_us=%u charge_us=%u",
                (unsigned long long)record.time_us, (unsigned)record.kind, (unsigned)record.operation,
                (unsigned long long)record.id, (unsigned long long)record.token, (int)record.cause,
                (unsigned)record.reserved_us, (unsigned)record.charged_us);
    }
    zp_diag_snapshot(&totals);
    if (totals.lost != reported_lost) {
        LOG_WRN("RADIO ring_lost=%u", (unsigned)totals.lost);
        reported_lost = totals.lost;
    }
    k_work_reschedule(k_work_delayable_from_work(work), K_MSEC(500));
}

K_WORK_DELAYABLE_DEFINE(radio_export, export_radio);

void zp_acceptance_start(void)
{
#ifdef ZP_SX1262_P1
    LOG_INF("ZephPacket heltec-sx1262-p1, BLE/UART, RX/CAD-only: LoRa TX and duty-cycle RX disabled");
#elif defined(ZP_SX1262_TX_LAB)
    LOG_INF("ZephPacket Heltec BLE dual RX/CAD, guarded AX.25 lab UART");
#else
    LOG_INF("ZephPacket Heltec BLE dual RX/CAD-only: LoRa TX and duty-cycle RX disabled");
#endif
    k_work_schedule(&radio_export, K_NO_WAIT);
}
