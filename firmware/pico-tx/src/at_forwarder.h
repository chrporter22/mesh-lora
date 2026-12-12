#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// AT forwarder: read $ENV lines from the sensor Pico (Pico B) over SENSOR_UART,
// build a PRD §5 frame, and forward it to the WaveShare HAT over HAT_UART via
// AT+SEND=<hex>.
//
// All TX-side paths are gated behind RADIO_SILENT (firmware/radio_silent.h).
// In silent mode the forwarder still runs its parser/buffer logic (so unit
// tests can assert on it) but skips the HAT UART write.
//
// Implementation note: this is a single-threaded cooperative loop driven by
// main(). The sensor UART is polled character-by-character with a small line
// buffer. No DMA, no interrupts on the TX path — TX is rare (~1 Hz) and the
// Pico has plenty of headroom.

// Max length of a $ENV,... line, matching pico-sensor's emit format.
#define AT_FWD_MAX_LINE_LEN   96

// Default values for fields the $ENV line doesn't carry.
#define AT_FWD_DEFAULT_HOP_LIMIT  3
#define AT_FWD_DEFAULT_WANT_ACK   0

// Result of parsing a $ENV line.
typedef struct {
    uint32_t seq;             // sequence number from the line
    float    t_c;             // temperature, Celsius
    float    h_pct;           // humidity, percent
    float    p_hpa;           // pressure, hPa
    float    g_ohms;          // gas resistance, ohms (-1.0 = heater off)
    float    t_chip_c;        // chip temperature, Celsius
    bool     valid;           // false if the line didn't parse
} at_fwd_env_t;

// Parse one $ENV,... line into an at_fwd_env_t. Returns true on success.
// Tolerates trailing \r\n, missing trailing fields default to 0.
bool at_fwd_parse_env(const char *line, size_t line_len, at_fwd_env_t *out);

// Build a PRD §5 frame from a parsed $ENV. `psk` must point to 32 bytes.
// Returns true on success and fills `out_bytes` / `out_len`.
bool at_fwd_build_frame(const at_fwd_env_t *env,
                        uint32_t packet_id,
                        const uint8_t *psk,
                        uint8_t *out_bytes, size_t out_buf_len,
                        size_t *out_len);

// Drive one tick of the forwarder. Called from main()'s loop. Reads any
// available bytes from SENSOR_UART, accumulates a line, parses on '\n',
// builds a frame, and (when RADIO_SILENT=0) sends AT+SEND=<hex> on HAT_UART.
//
// `packet_id` is incremented by this function on each successful TX. Pass
// a pointer to a persistent counter (e.g. a static in main.cpp).
//
// When RADIO_SILENT=1 the function still runs the parser (so a flashed Pico
// can self-test its parse path over USB-CDC), but the HAT UART write is
// skipped and `*packet_id` is not incremented.
void at_fwd_tick(uint32_t *packet_id);

// Print a one-shot summary of how many frames have been parsed/sent since
// boot. Called from main() on a slow timer (or after every N ticks) for
// observability over USB-CDC.
void at_fwd_print_stats(void);
