/* SPDX-License-Identifier: MIT */

#include "zephpacket/classify.h"

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../ax25/golden_vectors.h"
#include "mesh_vectors.h"

enum { FUZZ_TRIALS = 100000, FUZZ_MAX_LENGTH = 512 };

static uint32_t state;
static size_t trial;

#define REQUIRE(test) do { \
    if (!(test)) { \
        fprintf(stderr, "trial %zu, PRNG state 0x%08" PRIx32 ": %s\n", trial, state, #test); \
        abort(); \
    } \
} while (0)

static uint32_t random_word(void)
{
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return state;
}

static void check_input(const uint8_t *input, size_t length)
{
    zephpacket_rx_classification result = zephpacket_classify(input, length, true);
    zephpacket_rx_classification bad_phy = zephpacket_classify(input, length, false);
    REQUIRE(bad_phy.protocol == ZEPHPACKET_RX_NONE);
    REQUIRE(bad_phy.reason == ZEPHPACKET_RX_BAD_PHY_CRC);
    REQUIRE((result.protocol == ZEPHPACKET_RX_NONE) == (result.reason != ZEPHPACKET_RX_OK));

    ax25_frame decoded;
    memset(&decoded, 0x5a, sizeof(decoded));
    unsigned char before[sizeof(decoded)];
    memcpy(before, &decoded, sizeof(decoded));
    ax25_result error = ax25_decode(input, length, &decoded);
    REQUIRE((result.protocol == ZEPHPACKET_RX_AX25) == (error == AX25_OK));
    if (result.reason == ZEPHPACKET_RX_BAD_AX25) {
        REQUIRE(result.ax25_error == error);
    }

    if (error == AX25_OK) {
        uint8_t encoded[AX25_MAX_FRAME_SIZE];
        size_t written = 0;
        REQUIRE(ax25_encode(&decoded, encoded, sizeof(encoded), &written) == AX25_OK);
        REQUIRE(written == length && memcmp(encoded, input, length) == 0);
        written = SIZE_MAX;
        REQUIRE(ax25_encode(&decoded, encoded, length - 1, &written) == AX25_BUFFER_TOO_SMALL);
        REQUIRE(written == SIZE_MAX && memcmp(encoded, input, length) == 0);
    } else {
        REQUIRE(memcmp(before, &decoded, sizeof(decoded)) == 0);
    }

    if (length == 0 || length > AX25_MAX_FRAME_SIZE) {
        REQUIRE(result.reason == ZEPHPACKET_RX_BAD_LENGTH);
    }
    if (result.protocol == ZEPHPACKET_RX_MESHCORE) {
        REQUIRE(length >= 2 && length <= 255 && input[0] < 64);
    }
}

static size_t make_input(uint8_t *data)
{
    size_t mode = trial % 6;
    size_t length = random_word() % (FUZZ_MAX_LENGTH + 1u);
    switch (mode) {
    case 0:
        for (size_t i = 0; i < length; ++i) {
            data[i] = (uint8_t)random_word();
        }
        return length;
    case 1:
    case 2:
        length = sizeof(golden_full);
        memcpy(data, golden_full, length);
        break;
    case 3: {
        const struct mesh_vector *wire = &mesh_vectors[random_word() %
            (sizeof(mesh_vectors) / sizeof(mesh_vectors[0]))];
        length = wire->length;
        memcpy(data, wire->data, length);
        break;
    }
    case 4:
        /* Mutations of valid short AX.25 with recomputed FCS reach the structure checks. */
        length = sizeof(golden_ui);
        memcpy(data, golden_ui, length);
        break;
    default:
        /* Cut at a random byte with an exact-sized allocation at the caller. */
        length = random_word() % sizeof(golden_full);
        memcpy(data, golden_full, length);
        return length;
    }

    unsigned changes = random_word() % 9;
    for (unsigned i = 0; i < changes; ++i) {
        size_t index = random_word() % length;
        data[index] ^= (uint8_t)(1u << (random_word() % 8));
    }
    if (mode == 2 || mode == 4) {
        uint16_t fcs = ax25_fcs(data, length - 2);
        data[length - 2] = (uint8_t)fcs;
        data[length - 1] = (uint8_t)(fcs >> 8);
    }
    return length;
}

int main(void)
{
    static const uint32_t seeds[] = {0x1b25a5f1, 0x83a281f3, 0xc974013d};
    for (size_t i = 0; i < sizeof(seeds) / sizeof(seeds[0]); ++i) {
        state = seeds[i];
        printf("Seed 0x%08" PRIx32 ", %d trials\n", state, FUZZ_TRIALS);
        fflush(stdout);
        for (trial = 0; trial < FUZZ_TRIALS; ++trial) {
            uint8_t source[FUZZ_MAX_LENGTH];
            size_t length = make_input(source);
            uint8_t *input = malloc(length == 0 ? 1 : length);
            REQUIRE(input != NULL);
            memcpy(input, source, length);
            check_input(input, length);
            REQUIRE(memcmp(input, source, length) == 0);
            free(input);
        }
    }
    return EXIT_SUCCESS;
}
