#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// PRD §5 frame layout (post-sync; the sync word 0x4D is a radio config set
// via the WaveShare AT layer, not embedded in firmware data):
//
//   ┌──────────┬──────────┬──────────┬──────────┬──────────┬──────┐
//   │ hdr_len  │ header   │ nonce    │ payload  │ tag      │ crc  │
//   │ (u8)     │ (15 B)   │ (8 B)    │ (≤64 B)  │ (16 B)   │ (u32)│
//   └──────────┴──────────┴──────────┴──────────┴──────────┴──────┘
//
//   header = dst(4) | src(4) | channel_idx(1) | hop_limit(1) |
//            want_ack(1) | packet_id(4)
//
//   Encryption: AES-256-GCM with key = per-subchannel PSK (LORA_PSK[32]),
//   IV = nonce, AAD = header, plaintext = payload, tag appended.
//
//   CRC32 covers header || nonce || payload || tag (polynomial 0x04C11DB7,
//   IEEE 802.3 / Ethernet). Belt + suspenders against bit-flips before
//   GCM auth runs on the receiver.

#define LORA_FRAME_HDR_LEN_VAL  15
#define LORA_FRAME_NONCE_LEN    8
#define LORA_FRAME_TAG_LEN     16
#define LORA_FRAME_CRC_LEN      4
#define LORA_FRAME_MAX_PAYLOAD 64

// Total bytes in a built frame, excluding the radio-layer sync word.
#define LORA_FRAME_OVERHEAD    (1 + 15 + 8 + 16 + 4)  // 44 bytes
#define LORA_FRAME_MAX_BYTES   (LORA_FRAME_OVERHEAD + LORA_FRAME_MAX_PAYLOAD)

// Default address placeholders. Real values come from build-time config
// (and eventually Vault) per PRD §5. The Pi 5 gateway is dst; Pico B is src.
#define LORA_DEFAULT_SRC_ADDR  0x00000001UL
#define LORA_DEFAULT_DST_ADDR  0x00000002UL
#define LORA_DEFAULT_CHANNEL   0  // PRD §5: P1 ships with channel 0 only
#define LORA_DEFAULT_HOP_LIMIT 3
#define LORA_DEFAULT_WANT_ACK  0

// Big-endian wire format. Pico is little-endian; we byte-swap on build/decode.
//
// The 15-byte header layout (after the hdr_len byte):
//   [0..3]   dst          (BE)
//   [4..7]   src          (BE)
//   [8]      channel_idx
//   [9]      hop_limit
//   [10]     want_ack
//   [11..14] packet_id    (BE)
//
// We don't use a packed struct here because arm-none-eabi-gcc adds a padding
// byte for the trailing 32-bit field after the three bytes. Build the bytes
// with lora_write_be32/16 explicitly (see lora_frame.cpp).

// Inputs to lora_frame_build().
typedef struct {
    uint32_t dst;
    uint32_t src;
    uint8_t  channel_idx;
    uint8_t  hop_limit;
    uint8_t  want_ack;
    uint32_t packet_id;
    const uint8_t *payload;
    size_t         payload_len;
    const uint8_t *psk;            // 32 bytes
} lora_frame_input_t;

// Result of lora_frame_build(). `bytes` points into `out_buf` and is sized to
// the actual on-wire length (overhead + payload_len).
typedef struct {
    const uint8_t *bytes;
    size_t         len;
} lora_frame_output_t;

// Build a complete encrypted frame into out_buf.
// out_buf must be at least LORA_FRAME_MAX_BYTES (108) bytes.
// Returns true on success, false if payload_len > LORA_FRAME_MAX_PAYLOAD or
// any AES-GCM step fails.
bool lora_frame_build(const lora_frame_input_t *in,
                      uint8_t *out_buf,
                      size_t  out_buf_len,
                      lora_frame_output_t *out);

// Compute CRC32 over a buffer (polynomial 0x04C11DB7, init 0xFFFFFFFF,
// final XOR 0xFFFFFFFF). Exposed for unit testing.
uint32_t lora_crc32(const uint8_t *buf, size_t len);

// Big-endian helpers.
void lora_write_be32(uint8_t *dst, uint32_t v);
void lora_write_be16(uint8_t *dst, uint16_t v);
uint32_t lora_read_be32(const uint8_t *src);
