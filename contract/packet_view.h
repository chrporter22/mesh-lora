#pragma once

#include <cstdint>
#include <optional>
#include <string>

// PacketView — see contract/envelope.h for the shared definition.
// This header exists for services that consume packet data without needing
// the full Envelope union.

namespace contract {

struct PacketView {
    int64_t     packet_id;
    int64_t     received_at_ms;
    uint32_t    source_addr;
    uint32_t    dest_addr;
    uint8_t     channel_idx;
    int32_t     rssi;
    float       snr;
    float       freq_hz;
    uint8_t     spreading_factor;
    uint32_t    bandwidth_hz;
    float       coding_rate;
    float       airtime_ms;
    bool        crc_ok;
    bool        decrypted_ok;
    std::string payload_json;
};

}  // namespace contract
