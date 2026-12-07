/* SPDX-License-Identifier: MIT */

#include "zephpacket/classify.h"

enum {
    MESH_MAX_FRAME = 255,
    MESH_MAX_PATH = 64,
    MESH_MAX_PAYLOAD = 184,
    MESH_CIPHER_BLOCK = 16,
    MESH_REQ = 0,
    MESH_RESPONSE = 1,
    MESH_TEXT = 2,
    MESH_ACK = 3,
    MESH_ADVERT = 4,
    MESH_GROUP_TEXT = 5,
    MESH_GROUP_DATA = 6,
    MESH_ANON_REQ = 7,
    MESH_PATH = 8,
    MESH_TRACE = 9,
    MESH_MULTIPART = 10,
    MESH_CONTROL = 11,
    MESH_RAW_CUSTOM = 15,
};

static bool valid_ciphertext(size_t length, size_t prefix)
{
    return length > prefix && (length - prefix) % MESH_CIPHER_BLOCK == 0;
}

static zephpacket_rx_reason mesh_payload_reason(unsigned type, bool direct,
                                              unsigned hops, const uint8_t *payload,
                                              size_t length)
{
    bool valid;
    switch (type) {
    case MESH_REQ:
    case MESH_RESPONSE:
    case MESH_TEXT:
    case MESH_PATH:
        valid = valid_ciphertext(length, 4); /* Two hashes and two-byte MAC. */
        break;
    case MESH_GROUP_TEXT:
    case MESH_GROUP_DATA:
        valid = valid_ciphertext(length, 3); /* Channel hash and MAC. */
        break;
    case MESH_ANON_REQ:
        valid = valid_ciphertext(length, 35); /* Dest hash, public key and MAC. */
        break;
    case MESH_ACK:
        valid = length >= 4; /* The pinned ACK handler allows trailing bytes. */
        break;
    case MESH_ADVERT:
        valid = length >= 100; /* Public key, timestamp, signature, then app data. */
        break;
    case MESH_TRACE:
        if (!direct || length < 9) {
            return ZEPHPACKET_RX_BAD_MESH_PAYLOAD;
        }
        {
            unsigned hash_width = 1u << (payload[8] & 3u);
            size_t target_bytes = length - 9;
            valid = target_bytes % hash_width == 0 && hops <= target_bytes / hash_width;
        }
        break;
    case MESH_MULTIPART:
        valid = length >= 5 && (payload[0] & 15u) == MESH_ACK;
        break;
    case MESH_CONTROL:
        if (length == 0) {
            return ZEPHPACKET_RX_BAD_MESH_PAYLOAD;
        }
        if ((payload[0] & 0x80u) == 0) {
            /* Opaque routed control data, as supported by MeshCore. */
            valid = true;
        } else if (!direct || hops != 0) {
            valid = false;
        } else {
            switch (payload[0] & 0xf0u) {
            case 0x80: valid = length == 6 || length == 10; break;
            case 0x90: valid = length == 14 || length == 38; break;
            default: return ZEPHPACKET_RX_UNKNOWN_MESH_TYPE;
            }
        }
        break;
    case MESH_RAW_CUSTOM:
        valid = direct; /* Opaque payload, including an empty field. */
        break;
    default:
        return ZEPHPACKET_RX_UNKNOWN_MESH_TYPE;
    }

    return valid ? ZEPHPACKET_RX_OK : ZEPHPACKET_RX_BAD_MESH_PAYLOAD;
}

static zephpacket_rx_reason validate_mesh(const uint8_t *data, size_t length)
{
    unsigned route = data[0] & 3u;
    unsigned type = (data[0] >> 2) & 15u;
    bool direct = route >= 2;
    size_t prefix = (route == 0 || route == 3) ? 6u : 2u;
    if (length < prefix) {
        return ZEPHPACKET_RX_BAD_LENGTH;
    }

    unsigned path = data[prefix - 1];
    unsigned mode = path >> 6;
    unsigned hops = path & 63u;
    size_t path_bytes = hops * (mode + 1);
    /* Direct TRACE carries one SNR byte per already visited hop. */
    if (direct && type == MESH_TRACE) {
        if (path >= MESH_MAX_PATH) {
            return ZEPHPACKET_RX_BAD_MESH_PATH;
        }
    } else if (mode == 3) {
        return ZEPHPACKET_RX_BAD_MESH_PATH;
    }

    if (path_bytes > MESH_MAX_PATH || path_bytes > length - prefix) {
        return ZEPHPACKET_RX_BAD_MESH_PATH;
    }
    prefix += path_bytes;
    size_t payload_length = length - prefix;
    if (payload_length > MESH_MAX_PAYLOAD) {
        return ZEPHPACKET_RX_BAD_LENGTH;
    }
    return mesh_payload_reason(type, direct, hops, data + prefix, payload_length);
}

static bool ax25_prefix(uint8_t first)
{
    unsigned character = first >> 1;
    return (first & 1u) == 0 &&
           ((character >= 0x30 && character <= 0x39) ||
            (character >= 0x41 && character <= 0x5a));
}

static ax25_result validate_ax25(const uint8_t *data, size_t length)
{
    ax25_frame frame;
    return ax25_decode(data, length, &frame);
}

zephpacket_rx_classification zephpacket_classify(const uint8_t *data, size_t length,
                                               bool phy_crc_ok)
{
    zephpacket_rx_classification result = {ZEPHPACKET_RX_NONE, ZEPHPACKET_RX_OK, AX25_OK};
    if (!phy_crc_ok) {
        result.reason = ZEPHPACKET_RX_BAD_PHY_CRC;
        return result;
    }
    if (length == 0 || length > AX25_MAX_FRAME_SIZE || length > MESH_MAX_FRAME) {
        result.reason = ZEPHPACKET_RX_BAD_LENGTH;
        return result;
    }
    if (data == NULL) {
        result.reason = ZEPHPACKET_RX_BAD_INPUT;
        return result;
    }

    bool mesh_candidate = (data[0] >> 6) == 0;
    bool ax_candidate = ax25_prefix(data[0]);
    /* Fail closed if a subsequent profile introduces overlapping prefixes. */
    if (mesh_candidate && ax_candidate) {
        result.reason = ZEPHPACKET_RX_AMBIGUOUS;
    } else if (mesh_candidate) {
        result.reason = validate_mesh(data, length);
        if (result.reason == ZEPHPACKET_RX_OK) {
            result.protocol = ZEPHPACKET_RX_MESHCORE;
        }
    } else if (ax_candidate) {
        result.ax25_error = validate_ax25(data, length);
        if (result.ax25_error == AX25_OK) {
            result.protocol = ZEPHPACKET_RX_AX25;
        } else {
            result.reason = ZEPHPACKET_RX_BAD_AX25;
        }
    } else {
        result.reason = ZEPHPACKET_RX_UNKNOWN_PREFIX;
    }
    return result;
}
