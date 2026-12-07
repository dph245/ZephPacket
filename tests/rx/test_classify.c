/* SPDX-License-Identifier: MIT */

#include "zephpacket/classify.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../ax25/golden_vectors.h"
#include "mesh_vectors.h"

#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition); \
        exit(EXIT_FAILURE); \
    } \
} while (0)

struct wire_frame {
    const uint8_t *data;
    size_t length;
};

#define WIRE(frame) {frame, sizeof(frame)}
static const struct wire_frame valid_ax25[] = {
    WIRE(golden_ui), WIRE(golden_i_escape), WIRE(golden_rr), WIRE(golden_rnr),
    WIRE(golden_rej), WIRE(golden_sabm), WIRE(golden_disc), WIRE(golden_dm),
    WIRE(golden_ua), WIRE(golden_test), WIRE(golden_test_empty), WIRE(golden_full),
};

static void update_fcs(uint8_t *data, size_t length)
{
    size_t body = length - 2;
    uint16_t fcs = ax25_fcs(data, body);
    data[body] = (uint8_t)fcs;
    data[body + 1] = (uint8_t)(fcs >> 8);
}

static void test_first_bytes(void)
{
    bool ax_prefix[256] = {false};
    const uint8_t calls[] = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ";
    for (size_t i = 0; i < sizeof(calls) - 1; ++i) {
        ax_prefix[2u * calls[i]] = true;
    }

    unsigned ax_count = 0;
    unsigned mesh_count = 0;
    unsigned unknown_count = 0;
    for (unsigned first = 0; first < 256; ++first) {
        uint8_t frame[sizeof(golden_full)];
        memcpy(frame, golden_full, sizeof(frame));
        frame[0] = (uint8_t)first;
        update_fcs(frame, sizeof(frame));
        zephpacket_rx_classification result = zephpacket_classify(frame, sizeof(frame), true);
        bool mesh_prefix = first < 64;
        CHECK(!(mesh_prefix && ax_prefix[first]));
        if (ax_prefix[first]) {
            CHECK(result.protocol == ZEPHPACKET_RX_AX25);
            CHECK(result.reason == ZEPHPACKET_RX_OK);
            ++ax_count;
        } else if (mesh_prefix) {
            /* The AX.25 body is too long for MeshCore even after a maximum path. */
            CHECK(result.protocol == ZEPHPACKET_RX_NONE);
            CHECK(result.reason == ZEPHPACKET_RX_BAD_LENGTH ||
                  result.reason == ZEPHPACKET_RX_BAD_MESH_PATH);
            ++mesh_count;
        } else {
            CHECK(result.protocol == ZEPHPACKET_RX_NONE);
            CHECK(result.reason == ZEPHPACKET_RX_UNKNOWN_PREFIX);
            ++unknown_count;
        }
    }
    CHECK(ax_count == 36 && mesh_count == 64 && unknown_count == 156);
    printf("First bytes: %u AX.25, %u MeshCore candidates, %u unknown\n",
           ax_count, mesh_count, unknown_count);
}

static void test_mesh_vectors(void)
{
    for (size_t i = 0; i < sizeof(mesh_vectors) / sizeof(mesh_vectors[0]); ++i) {
        const struct mesh_vector *v = &mesh_vectors[i];
        zephpacket_rx_classification result = zephpacket_classify(v->data, v->length, true);
        zephpacket_rx_protocol expected = v->reason == ZEPHPACKET_RX_OK
                                         ? ZEPHPACKET_RX_MESHCORE : ZEPHPACKET_RX_NONE;
        if (result.reason != v->reason || result.protocol != expected) {
            fprintf(stderr, "MeshCore vector %s: protocol %d, reason %d\n",
                    v->name, result.protocol, result.reason);
            exit(EXIT_FAILURE);
        }
        CHECK(zephpacket_classify(v->data, v->length, false).protocol == ZEPHPACKET_RX_NONE);
    }

    ax25_frame decoded;
    CHECK(ax25_decode(mesh_random_fcs, sizeof(mesh_random_fcs), &decoded) == AX25_BAD_ADDRESS);
    CHECK(ax25_decode(mesh_forced_fcs, sizeof(mesh_forced_fcs), &decoded) == AX25_BAD_ADDRESS);
    CHECK(ax25_fcs(mesh_unknown_type_with_fcs, 2) ==
          (uint16_t)(mesh_unknown_type_with_fcs[2] | (mesh_unknown_type_with_fcs[3] << 8)));
}

static void test_matching_fcs_with_invalid_ax25(void)
{
    static const struct {
        struct wire_frame wire;
        ax25_result error;
    } cases[] = {
        {WIRE(golden_early_extension), AX25_BAD_ADDRESS},
        {WIRE(golden_reserved_clear), AX25_BAD_ADDRESS},
        {WIRE(golden_embedded_space), AX25_BAD_ADDRESS},
        {WIRE(golden_unsupported_srej), AX25_UNSUPPORTED_CONTROL},
        {WIRE(golden_unsupported_sabme), AX25_UNSUPPORTED_CONTROL},
        {WIRE(golden_rr_has_info), AX25_UNEXPECTED_INFORMATION},
        {WIRE(golden_missing_pid), AX25_TRUNCATED},
    };
    zephpacket_rx_classification odd_prefix =
        zephpacket_classify(golden_odd_callsign, sizeof(golden_odd_callsign), true);
    CHECK(odd_prefix.protocol == ZEPHPACKET_RX_NONE);
    CHECK(odd_prefix.reason == ZEPHPACKET_RX_UNKNOWN_PREFIX);

    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        zephpacket_rx_classification result =
            zephpacket_classify(cases[i].wire.data, cases[i].wire.length, true);
        CHECK(result.protocol == ZEPHPACKET_RX_NONE);
        CHECK(result.reason == ZEPHPACKET_RX_BAD_AX25);
        CHECK(result.ax25_error == cases[i].error);
    }
}

static size_t test_bit_errors(struct wire_frame wire, bool ax25)
{
    uint8_t data[AX25_MAX_FRAME_SIZE];
    memcpy(data, wire.data, wire.length);
    for (size_t i = 0; i < wire.length; ++i) {
        for (unsigned bit = 0; bit < 8; ++bit) {
            uint8_t mask = (uint8_t)(1u << bit);
            data[i] ^= mask;
            zephpacket_rx_classification bad_phy = zephpacket_classify(data, wire.length, false);
            CHECK(bad_phy.protocol == ZEPHPACKET_RX_NONE);
            CHECK(bad_phy.reason == ZEPHPACKET_RX_BAD_PHY_CRC);

            zephpacket_rx_classification good_phy = zephpacket_classify(data, wire.length, true);
            if (ax25) {
                ax25_frame decoded;
                CHECK(ax25_decode(data, wire.length, &decoded) == AX25_BAD_FCS);
                CHECK(good_phy.protocol == ZEPHPACKET_RX_NONE);
            } else {
                CHECK(good_phy.protocol != ZEPHPACKET_RX_AX25);
                if (i != 0 && data[0] == 0x3e && data[1] == 0) {
                    /* A bit change in opaque custom data preserves the wire form. */
                    CHECK(good_phy.protocol == ZEPHPACKET_RX_MESHCORE);
                }
            }
            data[i] ^= mask;
        }
    }
    return wire.length * 8;
}

static void test_truncation_and_length(void)
{
    for (size_t i = 0; i < sizeof(valid_ax25) / sizeof(valid_ax25[0]); ++i) {
        for (size_t length = 0; length < valid_ax25[i].length; ++length) {
            CHECK(zephpacket_classify(valid_ax25[i].data, length, true).protocol ==
                  ZEPHPACKET_RX_NONE);
        }
    }

    /* Six transport-prefix bytes, four path bytes, then one ciphertext block. */
    for (size_t length = 0; length < sizeof(mesh_text_transport_direct_two); ++length) {
        CHECK(zephpacket_classify(mesh_text_transport_direct_two, length, true).protocol ==
              ZEPHPACKET_RX_NONE);
    }

    uint8_t overlong[256] = {0};
    memcpy(overlong, mesh_custom_max, sizeof(mesh_custom_max));
    CHECK(zephpacket_classify(overlong, sizeof(overlong), true).reason == ZEPHPACKET_RX_BAD_LENGTH);
    CHECK(zephpacket_classify(golden_full, SIZE_MAX, true).reason == ZEPHPACKET_RX_BAD_LENGTH);
    CHECK(zephpacket_classify(NULL, 1, true).reason == ZEPHPACKET_RX_BAD_INPUT);
    CHECK(zephpacket_classify(NULL, 0, true).reason == ZEPHPACKET_RX_BAD_LENGTH);
}

int main(void)
{
    test_first_bytes();
    test_mesh_vectors();
    test_matching_fcs_with_invalid_ax25();
    test_truncation_and_length();

    size_t ax_bits = 0;
    for (size_t i = 0; i < sizeof(valid_ax25) / sizeof(valid_ax25[0]); ++i) {
        CHECK(zephpacket_classify(valid_ax25[i].data, valid_ax25[i].length, true).protocol ==
              ZEPHPACKET_RX_AX25);
        ax_bits += test_bit_errors(valid_ax25[i], true);
    }
    size_t mesh_bits = 0;
    for (size_t i = 0; i < sizeof(mesh_vectors) / sizeof(mesh_vectors[0]); ++i) {
        if (mesh_vectors[i].reason == ZEPHPACKET_RX_OK) {
            struct wire_frame wire = {mesh_vectors[i].data, mesh_vectors[i].length};
            mesh_bits += test_bit_errors(wire, false);
        }
    }
    printf("Single-bit mutations: %zu AX.25 and %zu MeshCore\n", ax_bits, mesh_bits);
    return EXIT_SUCCESS;
}
