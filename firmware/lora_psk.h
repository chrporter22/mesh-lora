#pragma once

#include <stdint.h>
#include <stdbool.h>

// 32-byte AES-256 key for the current LoRa subchannel.
// Generated at build time from the LORA_PSK_HEX environment variable via
// firmware/lora_psk.cmake. Source-of-truth is Vault
// secret/lora/channel/<idx>/psk (PRD §5); the build-time embed is the P1
// stand-in until Vault is deployed in P2+.
//
// Default (no LORA_PSK_HEX set) is all zeros — a PLACEHOLDER. A flashed Pico
// with RADIO_SILENT=0 and a zero PSK refuses to TX.

#ifdef __cplusplus
extern "C" {
#endif

extern const uint8_t LORA_PSK[32];

// Returns true iff the PSK is the all-zero placeholder.
bool lora_psk_is_placeholder(void);

#ifdef __cplusplus
}
#endif
