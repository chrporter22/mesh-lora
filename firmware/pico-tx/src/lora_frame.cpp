#include "lora_frame.h"
#include <string.h>

#include <mbedtls/gcm.h>
#include <mbedtls/cipher.h>

// ---- byte order ------------------------------------------------------------

void lora_write_be32(uint8_t *dst, uint32_t v) {
    dst[0] = (uint8_t)(v >> 24);
    dst[1] = (uint8_t)(v >> 16);
    dst[2] = (uint8_t)(v >> 8);
    dst[3] = (uint8_t)(v);
}

void lora_write_be16(uint8_t *dst, uint16_t v) {
    dst[0] = (uint8_t)(v >> 8);
    dst[1] = (uint8_t)(v);
}

uint32_t lora_read_be32(const uint8_t *src) {
    return ((uint32_t)src[0] << 24) | ((uint32_t)src[1] << 16) |
           ((uint32_t)src[2] << 8)  | (uint32_t)src[3];
}

// ---- CRC32 (IEEE 802.3) ---------------------------------------------------

uint32_t lora_crc32(const uint8_t *buf, size_t len) {
    uint32_t crc = 0xFFFFFFFFu;
    for (size_t i = 0; i < len; i++) {
        crc ^= (uint32_t)buf[i];
        for (int b = 0; b < 8; b++) {
            uint32_t mask = -(int32_t)(crc & 1u);
            crc = (crc >> 1) ^ (0xEDB88320u & mask);
        }
    }
    return crc ^ 0xFFFFFFFFu;
}

// ---- nonce derivation ------------------------------------------------------
//
// PRD §5 says "8-byte little-endian counter derived from packet_id and
// channel_idx". The exact mixing isn't pinned in the PRD, so we use:
//   nonce[0]        = channel_idx
//   nonce[1..4]     = packet_id (LE)
//   nonce[5..7]     = reserved (zero)
//
// The receiver MUST use the same formula when validating the IV.

static void derive_nonce(uint8_t out[LORA_FRAME_NONCE_LEN],
                         uint8_t channel_idx,
                         uint32_t packet_id) {
    out[0] = channel_idx;
    out[1] = (uint8_t)(packet_id & 0xFF);
    out[2] = (uint8_t)((packet_id >> 8) & 0xFF);
    out[3] = (uint8_t)((packet_id >> 16) & 0xFF);
    out[4] = (uint8_t)((packet_id >> 24) & 0xFF);
    out[5] = 0;
    out[6] = 0;
    out[7] = 0;
}

// ---- AES-256-GCM encryption -----------------------------------------------

static bool gcm_encrypt(const uint8_t key[32],
                        const uint8_t nonce[LORA_FRAME_NONCE_LEN],
                        const uint8_t *aad, size_t aad_len,
                        const uint8_t *plaintext, size_t plaintext_len,
                        uint8_t *ciphertext,
                        uint8_t tag[LORA_FRAME_TAG_LEN]) {
    mbedtls_gcm_context ctx;
    mbedtls_gcm_init(&ctx);

    int rc = mbedtls_gcm_setkey(&ctx, MBEDTLS_CIPHER_ID_AES, key, 256);
    if (rc != 0) { mbedtls_gcm_free(&ctx); return false; }

    rc = mbedtls_gcm_crypt_and_tag(&ctx,
                                   MBEDTLS_GCM_ENCRYPT,
                                   plaintext_len,
                                   nonce, LORA_FRAME_NONCE_LEN,
                                   aad, aad_len,
                                   plaintext, ciphertext,
                                   LORA_FRAME_TAG_LEN, tag);
    mbedtls_gcm_free(&ctx);
    return rc == 0;
}

// ---- frame build -----------------------------------------------------------
//
// Layout written into out_buf:
//   [0]                hdr_len (= 15)
//   [1..15]            header (15 bytes, BE-encoded fields)
//   [16..23]           nonce (8 bytes)
//   [24..24+p-1]       ciphertext (= payload, GCM-encrypted)
//   [24+p..24+p+15]    tag (16 bytes)
//   [24+p+16..end]     CRC32 BE (4 bytes)

bool lora_frame_build(const lora_frame_input_t *in,
                      uint8_t *out_buf,
                      size_t  out_buf_len,
                      lora_frame_output_t *out) {
    if (in == NULL || out_buf == NULL || out == NULL) return false;
    if (in->payload == NULL && in->payload_len > 0) return false;
    if (in->psk == NULL) return false;
    if (in->payload_len > LORA_FRAME_MAX_PAYLOAD) return false;

    size_t total = LORA_FRAME_OVERHEAD + in->payload_len;
    if (out_buf_len < total) return false;

    // hdr_len byte.
    out_buf[0] = LORA_FRAME_HDR_LEN_VAL;

    // header (packed struct, then re-encode fields BE into the same bytes).
    uint8_t *hdr = &out_buf[1];
    lora_write_be32(&hdr[0], in->dst);
    lora_write_be32(&hdr[4], in->src);
    hdr[8]  = in->channel_idx;
    hdr[9]  = in->hop_limit;
    hdr[10] = in->want_ack;
    lora_write_be32(&hdr[11], in->packet_id);

    // nonce.
    uint8_t *nonce = &out_buf[16];
    derive_nonce(nonce, in->channel_idx, in->packet_id);

    // AES-GCM over (header as AAD, payload as plaintext).
    uint8_t *ciphertext = &out_buf[24];
    uint8_t *tag = &out_buf[24 + in->payload_len];
    if (!gcm_encrypt(in->psk,
                     nonce,
                     hdr, LORA_FRAME_HDR_LEN_VAL,
                     in->payload, in->payload_len,
                     ciphertext,
                     tag)) {
        return false;
    }

    // CRC32 over header || nonce || ciphertext || tag.
    size_t crc_input_len = LORA_FRAME_HDR_LEN_VAL + LORA_FRAME_NONCE_LEN +
                           in->payload_len + LORA_FRAME_TAG_LEN;
    uint32_t crc = lora_crc32(&out_buf[1], crc_input_len);
    uint8_t *crc_out = &out_buf[24 + in->payload_len + LORA_FRAME_TAG_LEN];
    lora_write_be32(crc_out, crc);

    out->bytes = out_buf;
    out->len = total;
    return true;
}
