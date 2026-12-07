/* SPDX-License-Identifier: MIT */
#include "adapter.h"

static bool sx_command_ok(uint8_t status)
{
    const unsigned command = (status >> 1) & 7u;
    return command == 2 || command == 6;
}

bool zp_chip_read(struct zp_sim_chip *chip, enum zp_chip_operation op, struct zp_chip_status *status)
{
    if (chip->type == ZP_SX1262) {
        const uint8_t get_irq[] = {0x12, 0, 0, 0};
        const uint8_t get_status[] = {0xc0, 0};
        uint8_t irq[sizeof(get_irq)];
        uint8_t mode[sizeof(get_status)];
        if (!chip->transfer(chip->context, get_irq, irq, sizeof(irq)) ||
            !sx_command_ok(irq[1])) {
            return false;
        }
        status->irq = zp_sx1262_irq(op, true, (uint16_t)((irq[2] << 8) | irq[3]));
        /* A later mode-read failure must not discard the IRQ snapshot. */
        const bool mode_ok = chip->transfer(chip->context, get_status, mode, sizeof(mode));
        status->standby = mode_ok && sx_command_ok(mode[1]) &&
                          ((mode[1] >> 4) & 7u) == 2;
        return true;
    }

    /* LR1110 GetStatus: direct read under one CS assertion. Read exactly once
     * per observation. The reset field is read-to-clear. */
    uint8_t data[6];
    if (!chip->transfer(chip->context, NULL, data, sizeof(data))) {
        return false;
    }
    const unsigned command = data[0] >> 1;
    const bool intact = !(data[1] & 0xf0u) && (command == 2 || command == 3);
    const uint32_t irq = ((uint32_t)data[2] << 24) | ((uint32_t)data[3] << 16) |
                         ((uint32_t)data[4] << 8) | data[5];
    status->irq = zp_lr1110_irq(op, true, intact, irq);
    status->standby = intact && ((data[1] >> 1) & 7u) == 1;
    return intact;
}

bool zp_chip_standby(struct zp_sim_chip *chip)
{
    const uint8_t sx[] = {0x80, 0};
    const uint8_t lr[] = {0x01, 0x1c, 0};
    return chip->type == ZP_SX1262 ? chip->transfer(chip->context, sx, NULL, sizeof(sx))
                                  : chip->transfer(chip->context, lr, NULL, sizeof(lr));
}

bool zp_chip_route_dio(struct zp_sim_chip *chip, enum zp_chip_operation operation)
{
    if (chip->type == ZP_SX1262) {
        const uint16_t mask = operation == ZP_CHIP_CAD ? 0x0380 : 0x0201;
        const uint8_t high = (uint8_t)(mask >> 8);
        const uint8_t low = (uint8_t)mask;
        const uint8_t command[] = {0x08, high, low, high, low, 0, 0, 0, 0};
        return chip->transfer(chip->context, command, NULL, sizeof(command));
    }
    const uint16_t mask = operation == ZP_CHIP_CAD ? 0x0700 : 0x0404;
    const uint8_t command[] = {0x01, 0x13, 0, 0, (uint8_t)(mask >> 8), (uint8_t)mask,
                               0, 0, 0, 0};
    return chip->transfer(chip->context, command, NULL, sizeof(command));
}

bool zp_chip_clear(struct zp_sim_chip *chip)
{
    const uint8_t sx[] = {0x02, 0x03, 0xff};
    const uint8_t lr[] = {0x01, 0x14, 0xff, 0xff, 0xff, 0xff};
    return chip->type == ZP_SX1262 ? chip->transfer(chip->context, sx, NULL, sizeof(sx))
                                  : chip->transfer(chip->context, lr, NULL, sizeof(lr));
}

bool zp_chip_program_cad(struct zp_sim_chip *chip, struct zp_cad_params params)
{
    /* Both chips must return to standby after CAD. The chosen symbols,
     * threshold pair and family-specific encoding are independent of exit mode. */
    if (!params.symbols || params.symbols > 16 || (params.symbols & (params.symbols - 1))) {
        return false;
    }
    if (chip->type == ZP_SX1262) {
        uint8_t code = 0;
        for (uint8_t symbols = params.symbols; symbols > 1; symbols >>= 1) {
            ++code;
        }
        const uint8_t command[] = {0x88, code, params.peak, params.minimum, 0, 0, 0, 0};
        return chip->transfer(chip->context, command, NULL, sizeof(command));
    }
    const uint8_t command[] = {0x02, 0x0d, params.symbols, params.peak, params.minimum, 0, 0, 0, 0};
    return chip->transfer(chip->context, command, NULL, sizeof(command));
}

bool zp_chip_cad(struct zp_sim_chip *chip)
{
    const uint8_t sx[] = {0xc5};
    const uint8_t lr[] = {0x02, 0x18};
    return chip->type == ZP_SX1262 ? chip->transfer(chip->context, sx, NULL, sizeof(sx))
                                  : chip->transfer(chip->context, lr, NULL, sizeof(lr));
}
