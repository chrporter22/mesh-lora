#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// AT command set for the WaveShare SX1262 LoRaWAN/GNSS HAT (X003WZ16UJ,
// STM32WLE5 on-board). PRD §10 P1 step 4 calls for a thin AT forwarder in
// firmware/pico-tx/. This header is the ONE place that knows the AT command
// strings — when the WaveShare "LoRaWAN HAT AT command spec v1.x" is pulled
// (open sub-question in architecture-decisions), only this file changes.
//
// All commands are sent as ASCII lines terminated with "\r\n" over HAT_UART
// (see uart_config.h). Responses are matched against the patterns below.
//
// Convention:
//   AT_FWD_CMD_<NAME>             — the literal command string (no CRLF)
//   AT_FWD_RESP_<NAME>            — the expected OK response pattern
//   AT_FWD_RESP_ERR               — the expected ERROR response pattern
//
// We keep this header fully spec-agnostic for now: the constants below are
// PLACEHOLDER shapes consistent with typical WaveShare/RAK/Semtech HATs.
// Real values get dropped in when the spec is read.

// ---- device identification / setup (run once at boot, after PSK check) -----

#define AT_FWD_CMD_AT          "AT"
#define AT_FWD_RESP_AT_OK      "OK"

// Set the radio to raw-LoRa mode (not LoRaWAN MAC) and configure channel +
// sync word + spreading factor. The exact command set varies by HAT firmware
// version; placeholders below follow the typical LoRaWAN-HAT dialect.
#define AT_FWD_CMD_SET_MODE    "AT+MODE=LORA"
#define AT_FWD_CMD_SET_SYNC    "AT+SYNCWORD=4D"          // PRD §5: 0x4D
#define AT_FWD_CMD_SET_CHAN    "AT+CHANNEL=0"            // PRD §5: P1 = channel 0
#define AT_FWD_CMD_SET_SF      "AT+SF=7"                 // PRD §5: SF7/125 kHz
#define AT_FWD_CMD_SET_BW      "AT+BW=125"               // PRD §5: 125 kHz
#define AT_FWD_CMD_SET_PWR     "AT+POWER=14"             // PRD §5: 14 dBm
#define AT_FWD_CMD_SET_PREAMBLE "AT+PREAMBLE=16"         // PRD §5: preamble 16

#define AT_FWD_RESP_OK         "OK"
#define AT_FWD_RESP_ERR        "ERROR"

// ---- send a frame ----

// Send a frame whose body is hex-encoded. The HAT's AT layer accepts the
// payload either as hex or raw depending on firmware version; the placeholder
// below is hex. AT_FWD_MAX_HEX_FRAME must be large enough for
// LORA_FRAME_MAX_BYTES (= 108) → 216 hex chars.
#define AT_FWD_CMD_SEND_PREFIX "AT+SEND="
#define AT_FWD_CMD_SEND_SUFFIX "\r\n"

#define AT_FWD_MAX_HEX_FRAME   (LORA_FRAME_MAX_BYTES * 2 + 1)  // 217

// ---- response handling ----

// Match a response line against an expected pattern. Returns true on match.
// Pattern matching is exact-string for now (no wildcards). When the AT spec
// is pulled, this is the place to add glob/regex if needed.
bool at_resp_match(const char *line, size_t line_len, const char *pattern);

// Format an AT+SEND command into `out_buf` for a frame of `frame_len` raw
// bytes at `frame_bytes`. Returns the number of bytes written, or 0 if
// `out_buf_len` is too small.
size_t at_format_send(char *out_buf, size_t out_buf_len,
                      const uint8_t *frame_bytes, size_t frame_len);

// Convert a binary frame to lowercase hex into `out_hex`. `out_hex` must be
// at least 2 * frame_len + 1 bytes. Returns true on success.
bool at_frame_to_hex(const uint8_t *frame_bytes, size_t frame_len,
                     char *out_hex, size_t out_hex_len);
