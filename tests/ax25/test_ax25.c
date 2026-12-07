/* SPDX-License-Identifier: MIT */

#include "zephpacket/ax25.h"
#include "golden_vectors.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition)                                                        \
    do {                                                                        \
        if (!(condition)) {                                                     \
            fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition);       \
            exit(EXIT_FAILURE);                                                 \
        }                                                                       \
    } while (0)

static void check_address(const ax25_address *address, const char *call,
                          uint8_t ssid, bool flag)
{
    CHECK(address->callsign_length == strlen(call));
    CHECK(memcmp(address->callsign, call, address->callsign_length) == 0);
    CHECK(address->ssid == ssid);
    CHECK(address->address_flag == flag);
}

static void check_golden_frames(void)
{
    static const struct {
        const uint8_t *wire;
        size_t length;
        ax25_frame_type type;
        uint8_t ns;
        uint8_t nr;
        bool poll_final;
        uint8_t address_count;
        uint8_t pid_length;
        size_t info_length;
    } cases[] = {
        {golden_ui,         sizeof(golden_ui),         AX25_UI,   0, 0, false, 2, 1,   4},
        {golden_i_escape,   sizeof(golden_i_escape),   AX25_I,    7, 5, true,  4, 2,   2},
        {golden_rr,         sizeof(golden_rr),         AX25_RR,   0, 5, true,  2, 0,   0},
        {golden_rnr,        sizeof(golden_rnr),        AX25_RNR,  0, 7, false, 2, 0,   0},
        {golden_rej,        sizeof(golden_rej),        AX25_REJ,  0, 0, false, 2, 0,   0},
        {golden_sabm,       sizeof(golden_sabm),       AX25_SABM, 0, 0, true,  2, 0,   0},
        {golden_disc,       sizeof(golden_disc),       AX25_DISC, 0, 0, true,  2, 0,   0},
        {golden_dm,         sizeof(golden_dm),         AX25_DM,   0, 0, true,  2, 0,   0},
        {golden_ua,         sizeof(golden_ua),         AX25_UA,   0, 0, true,  2, 0,   0},
        {golden_test,       sizeof(golden_test),       AX25_TEST, 0, 0, true,  2, 0,   2},
        {golden_test_empty, sizeof(golden_test_empty), AX25_TEST, 0, 0, false, 2, 0,   0},
        {golden_full,       sizeof(golden_full),       AX25_UI,   0, 0, false, 8, 1, 195},
    };
    CHECK(sizeof(golden_rr) == AX25_MIN_FRAME_SIZE);
    CHECK(sizeof(golden_full) == AX25_MAX_FRAME_SIZE);
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        ax25_frame frame;
        CHECK(ax25_decode(cases[i].wire, cases[i].length, &frame) == AX25_OK);
        CHECK(frame.control.type == cases[i].type);
        CHECK(frame.control.send_sequence == cases[i].ns);
        CHECK(frame.control.receive_sequence == cases[i].nr);
        CHECK(frame.control.poll_final == cases[i].poll_final);
        CHECK(frame.address_count == cases[i].address_count);
        CHECK(frame.pid_length == cases[i].pid_length);
        CHECK(frame.information_length == cases[i].info_length);
        CHECK((frame.information == NULL) == (frame.information_length == 0));
        check_address(&frame.addresses[0], "N0DST", 15, frame.control.type != AX25_DM);
        check_address(&frame.addresses[1], "N0SRC", 0, frame.control.type == AX25_DM);
        if (frame.address_count >= 4) {
            check_address(&frame.addresses[2], "DIGI1", 1, true);
            check_address(&frame.addresses[3], "DIGI2", 15, false);
        }
        if (frame.control.type == AX25_I) {
            CHECK(frame.pid[0] == 0xff && frame.pid[1] == 0x01);
            CHECK(frame.information[0] == 0x5a && frame.information[1] == 0x00);
        }
        if (frame.control.type == AX25_UI) {
            CHECK(frame.pid[0] == 0xf0);
        }

        uint8_t encoded[AX25_MAX_FRAME_SIZE];
        size_t written = 0;
        CHECK(ax25_encode(&frame, encoded, cases[i].length, &written) == AX25_OK);
        CHECK(written == cases[i].length);
        CHECK(memcmp(encoded, cases[i].wire, written) == 0);
    }

    /* Encode from a semantic description independent of the decoder. */
    const uint8_t info[] = {0, 0xc0, 0xdb, 0xff};
    const ax25_frame frame = {
        .addresses = {{"N0DST", 5, 15, true}, {"N0SRC", 5, 0, false}},
        .address_count = 2,
        .control.type = AX25_UI,
        .pid = {0xf0},
        .pid_length = 1,
        .information = info,
        .information_length = sizeof(info),
    };
    uint8_t encoded[sizeof(golden_ui)];
    size_t written = 0;
    CHECK(ax25_encode(&frame, encoded, sizeof(encoded), &written) == AX25_OK);
    CHECK(written == sizeof(encoded));
    CHECK(memcmp(encoded, golden_ui, written) == 0);
}

static void check_invalid_frames(void)
{
    static const struct {
        const uint8_t *wire;
        size_t length;
        ax25_result expected;
    } cases[] = {
        {golden_overlong,          sizeof(golden_overlong),          AX25_FRAME_TOO_LARGE},
        {golden_too_many,          sizeof(golden_too_many),          AX25_TOO_MANY_ADDRESSES},
        {golden_no_extension,      sizeof(golden_no_extension),      AX25_TRUNCATED},
        {golden_early_extension,   sizeof(golden_early_extension),   AX25_BAD_ADDRESS},
        {golden_reserved_clear,    sizeof(golden_reserved_clear),    AX25_BAD_ADDRESS},
        {golden_odd_callsign,       sizeof(golden_odd_callsign),       AX25_BAD_ADDRESS},
        {golden_embedded_space,    sizeof(golden_embedded_space),    AX25_BAD_ADDRESS},
        {golden_lowercase,         sizeof(golden_lowercase),         AX25_BAD_ADDRESS},
        {golden_empty_callsign,    sizeof(golden_empty_callsign),    AX25_BAD_ADDRESS},
        {golden_punctuation,       sizeof(golden_punctuation),       AX25_BAD_ADDRESS},
        {golden_no_control,        sizeof(golden_no_control),        AX25_TRUNCATED},
        {golden_missing_pid,       sizeof(golden_missing_pid),       AX25_TRUNCATED},
        {golden_missing_pid_escape,sizeof(golden_missing_pid_escape),AX25_TRUNCATED},
        {golden_rr_has_info,       sizeof(golden_rr_has_info),       AX25_UNEXPECTED_INFORMATION},
        {golden_disc_has_info,     sizeof(golden_disc_has_info),     AX25_UNEXPECTED_INFORMATION},
        {golden_unsupported_srej,  sizeof(golden_unsupported_srej),  AX25_UNSUPPORTED_CONTROL},
        {golden_unsupported_sabme, sizeof(golden_unsupported_sabme), AX25_UNSUPPORTED_CONTROL},
        {golden_unsupported_xid,   sizeof(golden_unsupported_xid),   AX25_UNSUPPORTED_CONTROL},
        {golden_unsupported_frmr,  sizeof(golden_unsupported_frmr),  AX25_UNSUPPORTED_CONTROL},
    };
    ax25_frame frame = {.address_count = 42};
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        CHECK(ax25_decode(cases[i].wire, cases[i].length, &frame) == cases[i].expected);
        CHECK(frame.address_count == 42);
    }
    for (size_t length = 0; length < AX25_MIN_FRAME_SIZE; ++length) {
        CHECK(ax25_decode(golden_ui, length, &frame) == AX25_TRUNCATED);
    }
    CHECK(ax25_decode(NULL, AX25_MIN_FRAME_SIZE, &frame) == AX25_INVALID_ARGUMENT);
    CHECK(ax25_decode(golden_ui, sizeof(golden_ui), NULL) == AX25_INVALID_ARGUMENT);

    uint8_t corrupted[sizeof(golden_ui)];
    for (size_t i = 0; i < sizeof(corrupted); ++i) {
        for (unsigned bit = 0; bit < 8; ++bit) {
            memcpy(corrupted, golden_ui, sizeof(corrupted));
            corrupted[i] ^= (uint8_t)(1u << bit);
            CHECK(ax25_decode(corrupted, sizeof(corrupted), &frame) == AX25_BAD_FCS);
        }
    }
}

static void check_encode_failure(ax25_frame frame, size_t capacity, ax25_result result)
{
    uint8_t output[AX25_MAX_FRAME_SIZE];
    memset(output, 0x5a, sizeof(output));
    size_t written = 987;
    CHECK(ax25_encode(&frame, output, capacity, &written) == result);
    CHECK(written == 987);
    for (size_t i = 0; i < sizeof(output); ++i) {
        CHECK(output[i] == 0x5a);
    }
}

static void check_invalid_encode(void)
{
    ax25_frame base;
    CHECK(ax25_decode(golden_ui, sizeof(golden_ui), &base) == AX25_OK);
    check_encode_failure(base, sizeof(golden_ui) - 1, AX25_BUFFER_TOO_SMALL);
    ax25_frame invalid = base;
    invalid.information_length = SIZE_MAX;
    check_encode_failure(invalid, AX25_MAX_FRAME_SIZE, AX25_FRAME_TOO_LARGE);
    invalid = base;
    invalid.information = NULL;
    check_encode_failure(invalid, AX25_MAX_FRAME_SIZE, AX25_INVALID_ARGUMENT);
    invalid = base;
    invalid.address_count = 1;
    check_encode_failure(invalid, AX25_MAX_FRAME_SIZE, AX25_BAD_ADDRESS);
    invalid.address_count = AX25_MAX_ADDRESSES + 1;
    check_encode_failure(invalid, AX25_MAX_FRAME_SIZE, AX25_TOO_MANY_ADDRESSES);
    invalid = base;
    invalid.addresses[1].ssid = 16;
    check_encode_failure(invalid, AX25_MAX_FRAME_SIZE, AX25_BAD_ADDRESS);
    invalid = base;
    invalid.addresses[1].callsign_length = 7;
    check_encode_failure(invalid, AX25_MAX_FRAME_SIZE, AX25_BAD_ADDRESS);
    invalid = base;
    invalid.addresses[0].callsign[1] = ' ';
    check_encode_failure(invalid, AX25_MAX_FRAME_SIZE, AX25_BAD_ADDRESS);
    invalid = base;
    invalid.pid[0] = 0xff;
    check_encode_failure(invalid, AX25_MAX_FRAME_SIZE, AX25_BAD_PID);
    invalid = base;
    invalid.control.type = AX25_RR;
    invalid.pid_length = 0;
    check_encode_failure(invalid, AX25_MAX_FRAME_SIZE, AX25_UNEXPECTED_INFORMATION);
    invalid.control.send_sequence = 1;
    check_encode_failure(invalid, AX25_MAX_FRAME_SIZE, AX25_BAD_CONTROL);
    invalid = base;
    invalid.control.type = AX25_I;
    invalid.control.send_sequence = 8;
    check_encode_failure(invalid, AX25_MAX_FRAME_SIZE, AX25_BAD_CONTROL);
    invalid = base;
    invalid.control.type = (ax25_frame_type)100;
    check_encode_failure(invalid, AX25_MAX_FRAME_SIZE, AX25_UNSUPPORTED_CONTROL);
}

static void check_address_prefixes_and_sequences(void)
{
    const char valid[] = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ";
    ax25_frame frame;
    CHECK(ax25_decode(golden_ui, sizeof(golden_ui), &frame) == AX25_OK);
    uint8_t output[AX25_MAX_FRAME_SIZE];
    size_t length;
    for (size_t i = 0; i < sizeof(valid) - 1; ++i) {
        frame.addresses[0].callsign[0] = valid[i];
        CHECK(ax25_encode(&frame, output, sizeof(output), &length) == AX25_OK);
        CHECK(output[0] == (uint8_t)(2 * valid[i]));
        CHECK((output[0] & 0xc0) != 0);
        ax25_frame decoded;
        CHECK(ax25_decode(output, length, &decoded) == AX25_OK);
        CHECK(decoded.addresses[0].callsign[0] == valid[i]);
    }

    frame.control.type = AX25_I;
    for (unsigned ns = 0; ns < 8; ++ns) {
        for (unsigned nr = 0; nr < 8; ++nr) {
            for (unsigned pf = 0; pf < 2; ++pf) {
                frame.control.send_sequence = (uint8_t)ns;
                frame.control.receive_sequence = (uint8_t)nr;
                frame.control.poll_final = pf != 0;
                CHECK(ax25_encode(&frame, output, sizeof(output), &length) == AX25_OK);
                CHECK(output[14] == 2 * ns + 16 * pf + 32 * nr);
                ax25_frame decoded;
                CHECK(ax25_decode(output, length, &decoded) == AX25_OK);
                CHECK(decoded.control.send_sequence == ns);
                CHECK(decoded.control.receive_sequence == nr);
                CHECK(decoded.control.poll_final == (pf != 0));
            }
        }
    }
}

static void check_overlapping_information(void)
{
    uint8_t output[AX25_MAX_FRAME_SIZE];
    memcpy(output, golden_ui, sizeof(golden_ui));
    ax25_frame frame;
    CHECK(ax25_decode(output, sizeof(golden_ui), &frame) == AX25_OK);
    frame.addresses[2] = (ax25_address){"DIGI", 4, 13, true};
    frame.address_count = 3;

    size_t written;
    CHECK(ax25_encode(&frame, output, sizeof(output), &written) == AX25_OK);
    CHECK(written == sizeof(golden_ui) + 7);
    CHECK(ax25_decode(output, written, &frame) == AX25_OK);
    CHECK(frame.address_count == 3);
    check_address(&frame.addresses[2], "DIGI", 13, true);
    CHECK(frame.information_length == 4);
    CHECK(memcmp(frame.information, golden_ui + 16, 4) == 0);
    frame.address_count = 2;
    CHECK(ax25_encode(&frame, output, sizeof(output), &written) == AX25_OK);
    CHECK(written == sizeof(golden_ui));
    CHECK(memcmp(output, golden_ui, written) == 0);
}

int main(void)
{
    CHECK(ax25_fcs(NULL, 0) == 0);
    CHECK(ax25_fcs((const uint8_t *)"123456789", 9) == 0x906e);
    check_golden_frames();
    check_invalid_frames();
    check_invalid_encode();
    check_address_prefixes_and_sequences();
    check_overlapping_information();
    printf("AX.25 codec checks passed (sizeof frame %zu bytes)\n", sizeof(ax25_frame));
    return EXIT_SUCCESS;
}
