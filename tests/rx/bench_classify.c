/* SPDX-License-Identifier: MIT */

#define _POSIX_C_SOURCE 200809L

#include "zephpacket/classify.h"

#include <stdio.h>
#include <stdlib.h>
#include <time.h>

#include "../ax25/golden_vectors.h"
#include "mesh_vectors.h"

static double monotonic_seconds(void)
{
    struct timespec time;
    if (clock_gettime(CLOCK_MONOTONIC, &time) != 0) {
        perror("clock_gettime");
        exit(EXIT_FAILURE);
    }
    return (double)time.tv_sec + (double)time.tv_nsec * 1e-9;
}

static void measure(const char *label, const uint8_t *data, size_t length, bool crc_ok)
{
    enum { CALLS = 1000000, SAMPLES = 5 };
    double ns[SAMPLES];
    unsigned checksum = 0;
    for (size_t sample = 0; sample < SAMPLES; ++sample) {
        double start = monotonic_seconds();
        for (size_t i = 0; i < CALLS; ++i) {
            zephpacket_rx_classification result = zephpacket_classify(data, length, crc_ok);
            checksum += (unsigned)result.reason + (unsigned)result.protocol;
        }
        ns[sample] = (monotonic_seconds() - start) * 1e9 / CALLS;
    }
    for (size_t i = 1; i < SAMPLES; ++i) {
        double value = ns[i];
        size_t j = i;
        while (j > 0 && value < ns[j - 1]) {
            ns[j] = ns[j - 1];
            --j;
        }
        ns[j] = value;
    }
    printf("%-20s %6.1f ns/call (%.1f–%.1f, %u)\n",
           label, ns[SAMPLES / 2], ns[0], ns[SAMPLES - 1], checksum);
}

#define MEASURE(label, data) measure(label, data, sizeof(data), true)

int main(void)
{
    static const uint8_t unknown[] = {0xff};
    measure("PHY CRC failed", golden_full, sizeof(golden_full), false);
    MEASURE("Unknown prefix", unknown);
    MEASURE("MeshCore ACK", mesh_ack_direct_three);
    MEASURE("MeshCore 254 B", mesh_custom_max);
    MEASURE("MeshCore TRACE", mesh_trace_final);
    MEASURE("AX.25 17 B", golden_rr);
    MEASURE("AX.25 255 B", golden_full);
    return EXIT_SUCCESS;
}
