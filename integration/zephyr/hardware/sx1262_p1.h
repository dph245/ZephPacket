/* SPDX-License-Identifier: MIT */
#ifndef ZP_SX1262_P1_H
#define ZP_SX1262_P1_H

#ifdef ZP_SX1262_P1
#include <zephyr/device.h>
#include <zephyr/kernel.h>

enum zp_p1_stage {
    ZP_P1_LEAVE_RX, ZP_P1_PREP_STANDBY, ZP_P1_PARAMS, ZP_P1_PREP_MASK,
    ZP_P1_PREP_CLEAR, ZP_P1_PREP_DIO, ZP_P1_ARM, ZP_P1_TRIGGER,
    ZP_P1_IRQ, ZP_P1_IRQ_MODE, ZP_P1_DECISION, ZP_P1_FINAL_DEADLINE, ZP_P1_FOLLOW_RX,
    ZP_P1_CAD_STAGES,
    ZP_P1_STOP = ZP_P1_CAD_STAGES, ZP_P1_MASK, ZP_P1_STATUS, ZP_P1_CLEAR, ZP_P1_DIO,
    ZP_P1_RECOVERY_END
};

enum zp_p1_field {
    ZP_P1_BUSY_PRE, ZP_P1_SPI, ZP_P1_BUSY_POST, ZP_P1_CHECK, ZP_P1_RESULT,
    ZP_P1_GPIO_ARM, ZP_P1_GPIO_LEVEL, ZP_P1_GPIO_MASK, ZP_P1_FIELDS
};

enum zp_p1_origin {
    ZP_P1_CAD_STOP, ZP_P1_CAD_CLEANUP, ZP_P1_RX_TAKEOVER, ZP_P1_CONFIG_LOCKED
};

struct zp_p1_step {
    uint64_t us;
    int rc[ZP_P1_FIELDS];
    uint8_t opcode;
    uint8_t seen;
    uint8_t raw[4];
    uint8_t raw_len;
    uint8_t command;
};

struct zp_p1_cad {
    struct zp_p1_step steps[ZP_P1_CAD_STAGES];
    uint64_t token, dispatch, cutoff, handoff, start_upper, edge, decision_upper, final_upper;
    uint32_t minimum, bw_hz, irq;
    uint8_t sf, requested_symbols, params[7];
    bool params_valid, irq_valid, edge_valid, locked;
    unsigned first;
    bool result_valid;
    int result, returned;
};

struct zp_p1_recovery {
    struct zp_p1_step steps[ZP_P1_RECOVERY_END - ZP_P1_CAD_STAGES];
    uint64_t token;
    enum zp_p1_origin origin;
    int cause, result;
};

void zp_p1_cad_begin(struct zp_p1_cad *cad, const struct device *dev, uint64_t dispatch,
                     uint32_t budget);
void zp_p1_cad_end(int result, bool locked);
struct zp_p1_cad *zp_p1_current_cad(const struct device *dev);
void zp_p1_recovery_begin(struct zp_p1_recovery *recovery, const struct device *dev,
                          enum zp_p1_origin origin, int cause);
void zp_p1_recovery_end(int result);
void zp_p1_configured(void);
bool zp_p1_quiet_recovery(void);
bool zp_p1_in_recovery(const struct device *dev);
void zp_p1_arm_io(enum zp_p1_field field, int rc);
void zp_p1_write_begin(const struct device *dev, uint8_t opcode, const uint8_t *params);
void zp_p1_stage(const struct device *dev, enum zp_p1_stage stage, uint8_t opcode);
void zp_p1_io(const struct device *dev, enum zp_p1_field field, int rc);
void zp_p1_raw(const struct device *dev, const uint8_t *raw, uint8_t len,
               uint8_t command);
bool zp_p1_export(void);
#endif
#endif
