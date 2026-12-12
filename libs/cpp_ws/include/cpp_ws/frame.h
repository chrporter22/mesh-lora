#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace cpp_ws {

enum class Opcode : uint8_t {
    CONTINUATION = 0x0,
    TEXT         = 0x1,
    BINARY       = 0x2,
    CLOSE        = 0x8,
    PING         = 0x9,
    PONG         = 0xA,
};

struct Frame {
    bool       fin     = true;
    Opcode     opcode  = Opcode::TEXT;
    bool       masked  = false;
    std::vector<uint8_t> payload;     // unmasked application data
};

// One-shot encode of a single frame (server-to-client, no mask).
std::vector<uint8_t> encode(const Frame& f);

// Streaming decoder. Holds partial-frame state between calls.
class Decoder {
public:
    Decoder();

    struct FeedResult {
        std::optional<Frame> frame;     // ready frame, if any
        size_t               consumed = 0;
        bool                 error    = false;
        std::string          error_message;
    };

    FeedResult feed(const uint8_t* buf, size_t len);

    void reset();

private:
    enum class State { HEADER, PAYLOAD };
    State                 state_      = State::HEADER;
    std::vector<uint8_t>  buffer_;
    Frame                 pending_;
    uint64_t              payload_len_ = 0;
    bool                  masked_      = false;
};

}  // namespace cpp_ws
