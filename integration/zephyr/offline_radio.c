/* SPDX-License-Identifier: MIT */
#include "offline_radio.h"
#include "rx_dispatch.h"
#include "tx_events.h"
#include "hardware/diagnostic.h"
#include "hardware/acceptance.h"

#include <zephyr/sys/atomic.h>

static struct {
#ifndef ZP_SX1262_TX_LAB
    zp_radio manager;
    struct zp_tx_events events;
    bool claimed;
#endif
    const void *owner;
    atomic_t ax25_observed;
} candidate;

#ifndef ZP_SX1262_TX_LAB
static bool claim(void *context)
{
    ARG_UNUSED(context);
    if (candidate.claimed) {
        return false;
    }
    candidate.claimed = true;
    return true;
}

static bool quiesce(void *context, uint64_t *confirmed_us)
{
    ARG_UNUSED(context);
    ARG_UNUSED(confirmed_us);
    /* LoRaRadio retains passive RX/config. No qualified quiet transaction. */
    return false;
}

static bool configure(void *context, zp_radio_profile profile)
{
    ARG_UNUSED(context);
    ARG_UNUSED(profile);
    return false;
}

static bool rx_busy(void *context)
{
    ARG_UNUSED(context);
    return true;
}

static uint32_t reserve_us(void *context, size_t length)
{
    ARG_UNUSED(context);
    ARG_UNUSED(length);
    return 0;
}

static bool begin_cad(void *context, uint64_t token)
{
    ARG_UNUSED(context);
    ARG_UNUSED(token);
    return false;
}

static zp_radio_start begin_tx(void *context, uint64_t token, const uint8_t *frame,
                               size_t length, uint32_t reserve, uint64_t dispatch,
                               uint64_t deadline)
{
    ARG_UNUSED(context);
    ARG_UNUSED(token);
    ARG_UNUSED(frame);
    ARG_UNUSED(length);
    ARG_UNUSED(reserve);
    ARG_UNUSED(dispatch);
    ARG_UNUSED(deadline);
    /* No command or deferred trigger exists on this code path. */
    return ZP_RADIO_START_NO_RF;
}

static bool take_tx_event(void *context, uint64_t token, uint64_t through_us,
                          zp_radio_event *event)
{
    return zp_tx_take(context, token, through_us, event);
}

static bool stop_unqualified(void *context, uint64_t token)
{
    ARG_UNUSED(context);
    ARG_UNUSED(token);
    return false;
}

static bool stop_and_resolve(void *context, uint64_t token, bool clock_changed,
                             uint64_t *observed_us, zp_radio_event *event)
{
    return zp_tx_stop_and_resolve(context, token, clock_changed, observed_us,
                                  event, stop_unqualified, NULL);
}
#endif

bool zp_offline_claim(const void *radio)
{
    if (!radio) {
        return false;
    }
    if (candidate.owner) {
        return candidate.owner == radio;
    }
#ifndef ZP_SX1262_TX_LAB
    const zp_radio_driver driver = {
        .claim = claim,
        .quiesce = quiesce,
        .configure = configure,
        .rx_busy = rx_busy,
        .reserve_us = reserve_us,
        .begin_cad = begin_cad,
        .begin_tx = begin_tx,
        .take_tx_event = take_tx_event,
        .stop_and_resolve = stop_and_resolve,
    };
    /* No qualified operating band, protocol or timing parameters. */
    const zp_radio_config config = {
        .cad_timeout_us = 1, .cad_backoff_us = 1,
    };
    const zp_radio_profile profile = { 0 };
    zp_tx_events_init(&candidate.events);
    if (!zp_radio_init(&candidate.manager, driver, &candidate.events,
                       config, profile, zp_zephyr_now_us())) {
        return false;
    }
    zp_radio_set_diagnostics(&candidate.manager, zp_diag_record);
    zp_diag_note(ZP_DIAG_LOCKED, ZP_DIAG_TX, 0, zp_zephyr_now_us(), ZP_RADIO_OFFLINE);
#endif
    candidate.owner = radio;
#if ZP_RX_ACCEPTANCE
    zp_acceptance_start();
#endif
    return true;
}

bool zp_offline_submit(const void *radio, const uint8_t *frame, size_t length)
{
    if (candidate.owner != radio || !radio) {
        return false;
    }
#ifdef ZP_SX1262_TX_LAB
    ARG_UNUSED(frame);
    ARG_UNUSED(length);
    zp_diag_note(ZP_DIAG_SUBMIT_REFUSED, ZP_DIAG_TX, 0, zp_zephyr_now_us(), ZP_RADIO_DISABLED);
    return false;
#else
    const zp_radio_request request = {
        .protocol = ZP_RADIO_MESHCORE,
        .priority = ZP_RADIO_DATA,
    };
    uint64_t id;
    const zp_radio_submit_status status = zp_radio_submit(&candidate.manager, request, frame,
                                                         length, &id);
    if (status != ZP_RADIO_ACCEPTED)
        zp_diag_note(ZP_DIAG_SUBMIT_REFUSED, ZP_DIAG_TX, 0, zp_zephyr_now_us(), status);
    return status == ZP_RADIO_ACCEPTED;
#endif
}

size_t zp_offline_mesh_rx(const uint8_t *frame, size_t length, bool phy_verified,
                          uint8_t *dst, size_t capacity,
                          const struct zp_rx_observation *observation)
{
#if !ZP_RX_ACCEPTANCE
    ARG_UNUSED(observation);
#endif
    const zephpacket_rx_classification result = zp_rx_dispatch(frame, length, phy_verified,
                                                              dst, capacity);
    if (ZP_DUAL_PASSIVE && result.protocol == ZEPHPACKET_RX_AX25) {
        atomic_inc(&candidate.ax25_observed);
#if ZP_RX_ACCEPTANCE
        zp_acceptance_ax25(frame, length, observation);
#endif
    }
#if ZP_RX_ACCEPTANCE
    if (ZP_DUAL_PASSIVE && result.reason == ZEPHPACKET_RX_BAD_AX25 &&
        result.ax25_error == AX25_BAD_FCS) {
        zp_acceptance_bad_ax25_fcs(frame, length, observation);
    }
#endif
    return result.protocol == ZEPHPACKET_RX_MESHCORE ? length : 0;
}
