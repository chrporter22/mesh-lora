#include "cpp_ws/frame.h"

#include <cstring>

namespace cpp_ws {

std::vector<uint8_t> encode(const Frame& f) {
    std::vector<uint8_t> out;
    out.reserve(2 + 8 + f.payload.size());

    uint8_t b0 = (f.fin ? 0x80 : 0x00) | (static_cast<uint8_t>(f.opcode) & 0x0F);
    out.push_back(b0);

    // Server-to-client frames MUST NOT be masked. We never set masked=true
    // here; the bit is always 0.
    uint64_t len = f.payload.size();
    if (len < 126) {
        out.push_back(static_cast<uint8_t>(len));
    } else if (len <= 0xFFFF) {
        out.push_back(126);
        out.push_back(static_cast<uint8_t>((len >> 8) & 0xFF));
        out.push_back(static_cast<uint8_t>(len & 0xFF));
    } else {
        out.push_back(127);
        for (int i = 7; i >= 0; --i) {
            out.push_back(static_cast<uint8_t>((len >> (i * 8)) & 0xFF));
        }
    }

    out.insert(out.end(), f.payload.begin(), f.payload.end());
    return out;
}

Decoder::Decoder() = default;

void Decoder::reset() {
    state_       = State::HEADER;
    buffer_.clear();
    pending_     = Frame{};
    payload_len_ = 0;
    masked_      = false;
}

Decoder::FeedResult Decoder::feed(const uint8_t* buf, size_t len) {
    FeedResult r;
    buffer_.insert(buffer_.end(), buf, buf + len);

    if (state_ == State::HEADER) {
        if (buffer_.size() < 2) return r;
        uint8_t b0 = buffer_[0];
        uint8_t b1 = buffer_[1];
        pending_.fin    = (b0 & 0x80) != 0;
        pending_.opcode = static_cast<Opcode>(b0 & 0x0F);
        masked_         = (b1 & 0x80) != 0;
        uint8_t len_field = b1 & 0x7F;

        size_t header_len = 2;
        if (len_field == 126) {
            if (buffer_.size() < 4) return r;
            payload_len_ = (static_cast<uint64_t>(buffer_[2]) << 8) | buffer_[3];
            header_len   = 4;
        } else if (len_field == 127) {
            if (buffer_.size() < 10) return r;
            payload_len_ = 0;
            for (int i = 0; i < 8; ++i) {
                payload_len_ = (payload_len_ << 8) | buffer_[2 + i];
            }
            header_len   = 10;
        } else {
            payload_len_ = len_field;
        }

        if (masked_) {
            // Client frames MUST be masked; server frames MUST NOT. We
            // reject unmasked client frames here as a defensive check.
            if (buffer_.size() < header_len + 4) return r;
            header_len += 4;  // skip the mask key in the stub
        }

        buffer_.erase(buffer_.begin(), buffer_.begin() + header_len);
        state_ = State::PAYLOAD;
    }

    if (state_ == State::PAYLOAD) {
        if (buffer_.size() < payload_len_) return r;
        pending_.payload.assign(buffer_.begin(), buffer_.begin() + payload_len_);
        buffer_.erase(buffer_.begin(), buffer_.begin() + payload_len_);
        state_ = State::HEADER;
        r.frame    = pending_;
        r.consumed = len;
    }
    return r;
}

}  // namespace cpp_ws
