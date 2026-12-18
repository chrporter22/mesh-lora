#include "cpp_ws/frame.h"

#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace {

// Build a server-to-client frame buffer (unmasked) for a given payload.
// Used to round-trip via encode().
std::vector<uint8_t> make_server_frame(const std::string& payload) {
    std::vector<uint8_t> out;
    out.push_back(0x81);  // FIN=1, opcode=1 (TEXT)
    uint64_t len = payload.size();
    if (len < 126) {
        out.push_back(static_cast<uint8_t>(len));
    } else if (len <= 0xFFFF) {
        out.push_back(126);
        out.push_back(static_cast<uint8_t>((len >> 8) & 0xFF));
        out.push_back(static_cast<uint8_t>(len & 0xFF));
    }
    out.insert(out.end(), payload.begin(), payload.end());
    return out;
}

// Build a client-to-server frame buffer (masked per RFC 6455 §5.3) with
// the given mask key. Used to verify the Decoder XOR-unmasks correctly.
std::vector<uint8_t> make_client_frame(const std::string& payload,
                                        uint8_t k0, uint8_t k1,
                                        uint8_t k2, uint8_t k3) {
    std::vector<uint8_t> out;
    out.push_back(0x81);  // FIN=1, opcode=1 (TEXT)
    uint64_t len = payload.size();
    if (len < 126) {
        out.push_back(static_cast<uint8_t>(len) | 0x80);  // masked bit
    }
    out.push_back(k0); out.push_back(k1);
    out.push_back(k2); out.push_back(k3);
    uint8_t key[4] = {k0, k1, k2, k3};
    for (size_t i = 0; i < payload.size(); ++i) {
        out.push_back(static_cast<uint8_t>(payload[i]) ^ key[i & 3]);
    }
    return out;
}

int failures = 0;
#define EXPECT(cond)                                                          \
    do {                                                                       \
        if (!(cond)) {                                                         \
            std::fprintf(stderr, "FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); \
            ++failures;                                                        \
        }                                                                      \
    } while (0)

void test_encode_decode_unmasked_round_trip() {
    const std::string payload = R"({"t":"packet"})";
    auto wire = make_server_frame(payload);

    cpp_ws::Decoder d;
    auto r = d.feed(wire.data(), wire.size());
    EXPECT(!r.error);
    EXPECT(r.frame.has_value());
    EXPECT(r.frame->opcode == cpp_ws::Opcode::TEXT);
    EXPECT(r.frame->fin);
    std::string got(r.frame->payload.begin(), r.frame->payload.end());
    EXPECT(got == payload);
}

void test_decode_unmasks_client_frame() {
    // The bug: the original stub skipped the mask key bytes without
    // un-XORing the payload, so client frames decoded to garbage.
    const std::string payload = R"({"t":"packet","id":42})";
    const uint8_t k0 = 0x37, k1 = 0x21, k2 = 0x3F, k3 = 0xC0;
    auto wire = make_client_frame(payload, k0, k1, k2, k3);

    cpp_ws::Decoder d;
    auto r = d.feed(wire.data(), wire.size());
    EXPECT(!r.error);
    EXPECT(r.frame.has_value());
    std::string got(r.frame->payload.begin(), r.frame->payload.end());
    EXPECT(got == payload);
}

void test_decode_rejects_oversized_payload() {
    // Header claims a payload length of 2 MiB + 1 — above the 1 MiB cap.
    std::vector<uint8_t> wire;
    wire.push_back(0x81);  // FIN=1, opcode=1
    wire.push_back(127);   // 64-bit length follows
    uint64_t big = (1ull << 21) + 1;
    for (int i = 7; i >= 0; --i) {
        wire.push_back(static_cast<uint8_t>((big >> (i * 8)) & 0xFF));
    }
    cpp_ws::Decoder d;
    auto r = d.feed(wire.data(), wire.size());
    EXPECT(r.error);
    EXPECT(r.error_message.find("cap") != std::string::npos);
}

void test_decoder_partial_feeds_compose() {
    // Feed the wire in two halves; both halves together must yield the
    // original frame.
    const std::string payload = "hello world";
    auto wire = make_server_frame(payload);
    const size_t mid = wire.size() / 2;

    cpp_ws::Decoder d;
    auto a = d.feed(wire.data(), mid);
    EXPECT(!a.frame.has_value());
    auto b = d.feed(wire.data() + mid, wire.size() - mid);
    EXPECT(!b.error);
    EXPECT(b.frame.has_value());
    std::string got(b.frame->payload.begin(), b.frame->payload.end());
    EXPECT(got == payload);
}

}  // namespace

int main() {
    test_encode_decode_unmasked_round_trip();
    test_decode_unmasks_client_frame();
    test_decode_rejects_oversized_payload();
    test_decoder_partial_feeds_compose();
    if (failures != 0) {
        std::fprintf(stderr, "%d test(s) failed\n", failures);
        return 1;
    }
    std::printf("cpp_ws: all tests passed\n");
    return 0;
}
