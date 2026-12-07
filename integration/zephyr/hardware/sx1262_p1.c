/* SPDX-License-Identifier: MIT */
#include "sx1262_p1.h"
#include "tx_events.h"

#include <string.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/atomic.h>

LOG_MODULE_REGISTER(zp_sx1262_p1, LOG_LEVEL_INF);

/* Single SX1262 instance in the Heltec profile. Writers hold its native
 * operation mutex. Working records belong to the synchronous caller's stack.
 * The exporter reads only immutable records published by atomic_set(). */
#ifndef ZP_P1_HOST_TEST
BUILD_ASSERT(DT_NUM_INST_STATUS_OKAY(semtech_sx1262) == 1,
             "P1 capture requires exactly one SX1262 instance");
#endif

static struct zp_p1_cad first_cad;
static struct zp_p1_recovery first_recovery;
static atomic_t cad_ready, recovery_ready, later_cad, later_recovery;
static struct zp_p1_cad *active_cad;
static struct zp_p1_recovery *active_recovery;
static const struct device *owner;
static struct zp_p1_step *step;
static enum zp_p1_stage stage;
static uint64_t lock_token;
static int lock_cause;

static void increment(atomic_t *count)
{
    if (atomic_get(count) < INT32_MAX)
        atomic_inc(count);
}

void zp_p1_cad_begin(struct zp_p1_cad *cad, const struct device *dev, uint64_t dispatch,
                     uint32_t budget)
{
    *cad = (struct zp_p1_cad){.dispatch = dispatch, .cutoff = dispatch + budget,
                              .start_upper = UINT64_MAX, .first = ZP_P1_RECOVERY_END};
    owner = dev;
    active_cad = cad;
}

void zp_p1_cad_end(int result, bool locked)
{
    if (!active_cad->result_valid)
        active_cad->result = result;
    active_cad->returned = result;
    active_cad->locked = locked;
    if (result < 0 || locked) {
        if (!atomic_get(&cad_ready)) {
            first_cad = *active_cad;
            atomic_set(&cad_ready, 1);
        } else {
            increment(&later_cad);
        }
    }
    if (locked) {
        lock_token = active_cad->token;
        lock_cause = active_cad->result < 0 ? active_cad->result : result;
    }
    active_cad = NULL;
    owner = NULL;
    step = NULL;
}

struct zp_p1_cad *zp_p1_current_cad(const struct device *dev)
{
    return dev == owner ? active_cad : NULL;
}

void zp_p1_recovery_begin(struct zp_p1_recovery *recovery, const struct device *dev,
                          enum zp_p1_origin origin, int cause)
{
    *recovery = (struct zp_p1_recovery){
        .origin = origin, .token = active_cad ? active_cad->token : lock_token,
        .cause = origin == ZP_P1_CONFIG_LOCKED ? lock_cause : cause,
    };
    owner = dev;
    active_recovery = recovery;
}

void zp_p1_recovery_end(int result)
{
    active_recovery->result = result;
    if (result < 0) {
        if (!atomic_get(&recovery_ready)) {
            first_recovery = *active_recovery;
            atomic_set(&recovery_ready, 1);
        } else {
            increment(&later_recovery);
        }
    }
    active_recovery = NULL;
    step = NULL;
    if (!active_cad)
        owner = NULL;
}

void zp_p1_configured(void)
{
    lock_token = 0;
    lock_cause = 0;
}

bool zp_p1_quiet_recovery(void)
{
    return active_recovery && active_recovery->origin == ZP_P1_CONFIG_LOCKED &&
           atomic_get(&recovery_ready);
}

void zp_p1_stage(const struct device *dev, enum zp_p1_stage next, uint8_t opcode)
{
    if (dev != owner)
        return;

    stage = next;
    step = next >= ZP_P1_CAD_STAGES
         ? &active_recovery->steps[next - ZP_P1_CAD_STAGES]
         : &active_cad->steps[next];
    if (opcode)
        step->opcode = opcode;
}

void zp_p1_io(const struct device *dev, enum zp_p1_field field, int rc)
{
    if (dev != owner || !step)
        return;

    step->rc[field] = rc;
    step->seen |= 1U << field;
    if (field == ZP_P1_RESULT)
        step->us = zp_zephyr_now_us();
    if (rc < 0 && active_cad &&
        active_cad->first == ZP_P1_RECOVERY_END)
        active_cad->first = stage;
}

bool zp_p1_in_recovery(const struct device *dev)
{
    return dev == owner && active_recovery;
}

void zp_p1_arm_io(enum zp_p1_field field, int rc)
{
    if (step && active_cad && (stage == ZP_P1_ARM || stage == ZP_P1_FOLLOW_RX))
        zp_p1_io(owner, field, rc);
}

void zp_p1_write_begin(const struct device *dev, uint8_t opcode, const uint8_t *params)
{
    if (dev != owner || !step)
        return;

    if (params && active_cad && stage == ZP_P1_PREP_STANDBY) {
        zp_p1_stage(dev, ZP_P1_PARAMS, opcode);
        memcpy(active_cad->params, params, sizeof(active_cad->params));
        active_cad->params_valid = true;
    }
    step->opcode = opcode;
}

void zp_p1_raw(const struct device *dev, const uint8_t *raw, uint8_t len,
               uint8_t command)
{
    if (dev != owner || !step)
        return;

    memcpy(step->raw, raw, len);
    step->raw_len = len;
    step->command = command;
}

static void export_step(const char *scope, unsigned index, const struct zp_p1_step *item)
{
    if (!item->seen)
        return;

    LOG_INF("P1 %s step=%u us=%llu op=0x%02x seen=0x%02x busy_pre=%d spi=%d busy_post=%d check=%d rc=%d",
            scope, index, (unsigned long long)item->us, item->opcode, item->seen,
            item->rc[ZP_P1_BUSY_PRE], item->rc[ZP_P1_SPI], item->rc[ZP_P1_BUSY_POST],
            item->rc[ZP_P1_CHECK], item->rc[ZP_P1_RESULT]);
    if (item->seen & ((1U << ZP_P1_GPIO_ARM) | (1U << ZP_P1_GPIO_LEVEL) | (1U << ZP_P1_GPIO_MASK)))
        LOG_INF("P1 %s step=%u gpio_arm=%d dio1=%d gpio_mask=%d", scope, index,
                item->rc[ZP_P1_GPIO_ARM], item->rc[ZP_P1_GPIO_LEVEL], item->rc[ZP_P1_GPIO_MASK]);
    if (item->raw_len)
        LOG_INF("P1 %s step=%u raw_len=%u raw=%02x %02x %02x %02x cmd_status=%u",
                scope, index, item->raw_len, item->raw[0], item->raw[1], item->raw[2],
                item->raw[3], item->command);
}

bool zp_p1_export(void)
{
    static bool cad_header, recovery_header;
    static unsigned cad_step, recovery_step = ZP_P1_CAD_STAGES;
    static uint32_t next_cad = 1, next_recovery = 1;

    if (!cad_header && atomic_get(&cad_ready)) {
        const struct zp_p1_cad *cad = &first_cad;
        LOG_INF("P1 CAD token=%llu first=%u rc=%d returned=%d locked=%u irq_valid=%u irq=0x%04x",
                (unsigned long long)cad->token, cad->first, cad->result, cad->returned, cad->locked,
                cad->irq_valid, cad->irq);
        LOG_INF("P1 CAD sf=%u bw_hz=%u requested_symbols=%u symbols=%u params_valid=%u params=%02x %02x %02x %02x %02x %02x %02x",
                cad->sf, cad->bw_hz, cad->requested_symbols,
                cad->params_valid ? 1U << cad->params[0] : 0U, cad->params_valid,
                cad->params[0], cad->params[1], cad->params[2], cad->params[3],
                cad->params[4], cad->params[5], cad->params[6]);
        LOG_INF("P1 CAD dispatch=%llu cutoff=%llu minimum=%u handoff=%llu start_upper=%llu edge_valid=%u edge=%llu",
                (unsigned long long)cad->dispatch, (unsigned long long)cad->cutoff, cad->minimum,
                (unsigned long long)cad->handoff, (unsigned long long)cad->start_upper, cad->edge_valid,
                (unsigned long long)cad->edge);
        LOG_INF("P1 CAD decision_upper=%llu final_upper=%llu",
                (unsigned long long)cad->decision_upper, (unsigned long long)cad->final_upper);
        cad_header = true;
        return true;
    }
    if (!recovery_header && atomic_get(&recovery_ready)) {
        LOG_INF("P1 RECOVERY origin=%u token=%llu cause=%d rc=%d",
                first_recovery.origin, (unsigned long long)first_recovery.token, first_recovery.cause,
                first_recovery.result);
        recovery_header = true;
        return true;
    }
    if (cad_header && cad_step <= ZP_P1_CAD_STAGES) {
        while (cad_step < ZP_P1_CAD_STAGES) {
            unsigned index = cad_step++;
            if (first_cad.steps[index].seen) {
                export_step("CAD", index, &first_cad.steps[index]);
                return true;
            }
        }
        ++cad_step;
        LOG_INF("P1 CAD complete");
        return true;
    }
    if (recovery_header && recovery_step <= ZP_P1_RECOVERY_END) {
        while (recovery_step < ZP_P1_RECOVERY_END) {
            unsigned index = recovery_step++;
            const struct zp_p1_step *item = &first_recovery.steps[index - ZP_P1_CAD_STAGES];
            if (item->seen) {
                export_step("RECOVERY", index, item);
                return true;
            }
        }
        ++recovery_step;
        LOG_INF("P1 RECOVERY complete");
        return true;
    }

    /* Bound UART traffic independently of retry frequency. Keep counting
     * every later failure up to saturation, including different failures. */
    const uint32_t cad_count = atomic_get(&later_cad);
    const uint32_t recovery_count = atomic_get(&later_recovery);
    if (cad_count >= next_cad || recovery_count >= next_recovery) {
        LOG_INF("P1 later_cad=%u later_recovery=%u", cad_count, recovery_count);
        while (next_cad <= cad_count)
            next_cad <<= 1;
        while (next_recovery <= recovery_count)
            next_recovery <<= 1;
        return true;
    }
    return false;
}
