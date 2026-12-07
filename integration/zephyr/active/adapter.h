/* SPDX-License-Identifier: MIT */
#ifndef ZP_ACTIVE_ADAPTER_H
#define ZP_ACTIVE_ADAPTER_H

#include "tx_events.h"
#include "irq_snapshot.h"

enum zp_chip { ZP_SX1262, ZP_LR1110 };
enum zp_sim_trigger { ZP_SIM_BLOCKED, ZP_SIM_STARTED, ZP_SIM_UNCERTAIN };

struct zp_cad_params {
    uint8_t symbols;
    uint8_t peak;
    uint8_t minimum;
};

struct zp_sim_chip {
    enum zp_chip type;
    void *context;
    /* One bounded BUSY/CS transaction. NULL tx clocks zeroes, NULL rx discards. */
    bool (*transfer)(void *context, const uint8_t *tx, uint8_t *rx, size_t size);
    bool (*dio_low)(void *context);
    bool (*rf_quiet)(void *context); /* Independent model witness, not BUSY or mode. */
    bool (*configure)(void *context, zp_radio_profile profile, struct zp_cad_params *cad);
    enum zp_sim_trigger (*tx)(void *context, uint64_t token, const uint8_t *frame,
                              size_t length, uint32_t airtime_us);
    /* One lifetime claim per simulated physical endpoint. */
    atomic_ptr_t owner;
};

struct zp_sim_bounds {
    uint32_t cad_min_us;
    uint32_t cad_max_us;
    uint32_t cad_timeout_us;
    uint32_t start_us;
    uint32_t irq_slack_us;
    uint32_t airtime_us;
};

struct zp_sim_edge {
    uint64_t captured_us;
    uint64_t end_us; /* Synthetic RF witness, zero when unavailable. */
};

struct zp_sim_adapter {
    struct zp_tx_events events;
    struct k_spinlock capture_lock;
    struct zp_sim_chip *chip;
    struct zp_sim_bounds bounds;
    struct zp_cad_params cad;
    k_tid_t executor;
    uint64_t token;
    uint64_t cutoff;
    uint64_t dispatch;
    uint64_t cad_started_by_us;
    uint64_t latest_start;
    uint32_t airtime;
    struct zp_sim_edge edge;
    enum zp_chip_operation operation;
    bool edge_valid;
    bool capture_open;
    bool ready;
    bool integrity_lost;
};

zp_radio_driver zp_sim_adapter_init(struct zp_sim_adapter *adapter,
                                    struct zp_sim_chip *chip, struct zp_sim_bounds bounds);
/* Models a DIO ISR tagged by an operation already armed before its trigger. */
bool zp_sim_dio(struct zp_sim_adapter *adapter, uint64_t token,
                enum zp_chip_operation operation, uint64_t end_us);
bool zp_sim_take_cad(struct zp_sim_adapter *adapter, zp_radio_event *event);

struct zp_chip_status {
    enum zp_chip_irq irq;
    bool standby;
};

bool zp_chip_read(struct zp_sim_chip *chip, enum zp_chip_operation op, struct zp_chip_status *status);
bool zp_chip_standby(struct zp_sim_chip *chip);
bool zp_chip_route_dio(struct zp_sim_chip *chip, enum zp_chip_operation operation);
bool zp_chip_clear(struct zp_sim_chip *chip);
bool zp_chip_program_cad(struct zp_sim_chip *chip, struct zp_cad_params params);
bool zp_chip_cad(struct zp_sim_chip *chip);

#endif
