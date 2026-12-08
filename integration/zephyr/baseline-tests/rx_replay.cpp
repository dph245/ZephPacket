/* SPDX-License-Identifier: MIT */
#include "dispatcher_fixture.h"
#include "rx_dispatch.h"

#include <mesh/Mesh.h>
#include <cstring>
#include <iterator>
#include <utility>

#include "../../../tests/ax25/golden_vectors.h"
#include "../../../tests/rx/mesh_vectors.h"

namespace {
using Bytes = std::vector<uint8_t>;

struct ReplayRadio : test_support::Radio {
    bool filter;
    explicit ReplayRadio(bool enabled) : filter(enabled) {}
    int recvRaw(uint8_t *dst, int capacity) override {
        if (!filter) {
            return Radio::recvRaw(dst, capacity);
        }
        while (!incoming.empty()) {
            auto frame = std::move(incoming.front());
            incoming.pop_front();
            const auto result = zp_rx_dispatch(frame.data(), frame.size(), true, dst,
                                               size_t(capacity));
            if (result.protocol == ZEPHPACKET_RX_MESHCORE) {
                return int(frame.size());
            }
        }
        return 0;
    }
};

struct Rng : mesh::RNG {
    void random(uint8_t *dst, size_t len) override { std::memset(dst, 0, len); }
};
struct Rtc : mesh::RTCClock {
    uint32_t getCurrentTime() override { return 0; }
    void setCurrentTime(uint32_t) override {}
};
struct Tables : mesh::MeshTables {
    bool wasSeen(const mesh::Packet*) override { return false; }
    void markSeen(const mesh::Packet*) override {}
    void clear(const mesh::Packet*) override {}
};
struct ReplayMesh : mesh::Mesh {
    ReplayMesh(mesh::Radio& radio, mesh::MillisecondClock& clock, mesh::RNG& rng,
               mesh::RTCClock& rtc, mesh::PacketManager& pool, mesh::MeshTables& tables)
        : Mesh(radio, clock, rng, rtc, pool, tables) {}
    std::vector<Bytes> raw, control, custom;
    size_t processed = 0;

    void logRxRaw(float snr, float rssi, const uint8_t *bytes, int len) override {
        CHECK(snr == -2.25f && rssi == -90.0f);
        raw.emplace_back(bytes, bytes + len);
    }
    mesh::DispatcherAction onRecvPacket(mesh::Packet *pkt) override {
        ++processed;
        CHECK(pkt->getSNR() == -2.25f);
        return Mesh::onRecvPacket(pkt);
    }
    void onControlDataRecv(mesh::Packet *pkt) override {
        control.emplace_back(pkt->payload, pkt->payload + pkt->payload_len);
    }
    void onRawDataRecv(mesh::Packet *pkt) override {
        custom.emplace_back(pkt->payload, pkt->payload + pkt->payload_len);
    }
};

void replay(bool filtered)
{
    ReplayRadio radio(filtered);
    test_support::Clock clock;
    StaticPoolPacketManager pool;
    Rng rng;
    Rtc rtc;
    Tables tables;
    ReplayMesh stack(radio, clock, rng, rtc, pool, tables);
    stack.begin();

    std::vector<Bytes> expected;
    std::vector<Bytes> expected_control = {
        {mesh_discover_short + 2, std::end(mesh_discover_short)},
        {mesh_discover_since + 6, std::end(mesh_discover_since)},
        {mesh_discover_prefix + 2, std::end(mesh_discover_prefix)},
        {mesh_discover_full + 2, std::end(mesh_discover_full)},
        {mesh_discover_request_trailing + 2, std::end(mesh_discover_request_trailing)},
        {0xa0, 0x01},
        {mesh_discover_response_trailing + 2, std::end(mesh_discover_response_trailing)},
    };
    const std::vector<Bytes> expected_custom = {
        {},
        {mesh_forced_fcs + 2, std::end(mesh_forced_fcs)},
        {mesh_random_fcs + 2, std::end(mesh_random_fcs)},
    };
    for (const auto& vector : mesh_vectors) {
        if (vector.reason == ZEPHPACKET_RX_OK) {
            expected.emplace_back(vector.data, vector.data + vector.length);
        }
    }

    /* Every high-bit CONTROL discriminator reaches the opaque callback in
     * Direct and Transport-Direct, regardless of the following bytes. */
    for (unsigned flags = 0x80; flags <= 0xff; ++flags) {
        auto flag = uint8_t(flags);
        expected.push_back({0x2e, 0x00, flag});
        expected.push_back({0x2f, 0x21, 0x43, 0x65, 0x87, 0x80, flag, 0x01});
        expected_control.push_back({flag});
        expected_control.push_back({flag, 0x01});
    }
    for (const auto& frame : expected) {
        if (filtered) {
            radio.incoming.emplace_back(golden_ui, golden_ui + sizeof(golden_ui));
            radio.incoming.emplace_back(mesh_unknown_type_c,
                                        mesh_unknown_type_c + sizeof(mesh_unknown_type_c));
        }
        radio.incoming.push_back(frame);
    }
    stack.loop();
    stack.loop();

    CHECK(radio.incoming.empty());
    CHECK(stack.raw == expected && stack.processed == expected.size());
    CHECK(stack.control == expected_control);
    CHECK(stack.custom == expected_custom);
    CHECK(radio.attempts == 0 && pool.getOutboundTotal() == 0);
}
}

TEST(zp_baseline_rx, "ZP-RX-BASELINE", "Unfiltered pinned Mesh dispatcher accepts the replay bytes") {
    replay(false);
}

TEST(zp_candidate_rx, "ZP-RX-CANDIDATE", "RX gate preserves the pinned Mesh dispatcher and control callbacks") {
    replay(true);
}
