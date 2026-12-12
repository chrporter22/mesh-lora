#include "at_forwarder.h"
#include "at_cmd.h"
#include "lora_frame.h"
#include "uart_config.h"
#include "../../radio_silent.h"
#include "../../lora_psk.h"

#include "pico/stdlib.h"
#include "hardware/uart.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

// ---- $ENV parser -----------------------------------------------------------
//
// Expected line shape (from pico-sensor):
//   $ENV,seq=N,t=21.34,h=44.10,p=1013.2,g=-1.00,t_chip=21.34\r\n
//
// We accept the fields in any order, tolerate missing trailing fields, and
// reject lines that don't start with "$ENV,".

bool at_fwd_parse_env(const char *line, size_t line_len, at_fwd_env_t *out) {
    if (line == NULL || out == NULL) return false;
    out->valid = false;

    if (line_len < 5 || memcmp(line, "$ENV,", 5) != 0) return false;

    // Walk comma-separated fields. Each field is "key=value".
    const char *p = line + 5;
    const char *end = line + line_len;

    while (p < end) {
        const char *eq = (const char *)memchr(p, '=', (size_t)(end - p));
        if (eq == NULL) break;
        size_t key_len = (size_t)(eq - p);

        const char *val_start = eq + 1;
        const char *comma = (const char *)memchr(val_start, ',', (size_t)(end - val_start));
        const char *val_end = comma != NULL ? comma : end;
        size_t val_len = (size_t)(val_end - val_start);

        // Tiny copy + NUL-terminate for strtof/strtoul.
        char buf[24];
        if (key_len >= sizeof(buf) || val_len >= sizeof(buf)) {
            // skip this field, keep walking
        } else {
            memcpy(buf, val_start, val_len);
            buf[val_len] = '\0';

            if (key_len == 3 && memcmp(p, "seq", 3) == 0) {
                out->seq = (uint32_t)strtoul(buf, NULL, 10);
            } else if (key_len == 1 && p[0] == 't') {
                out->t_c = strtof(buf, NULL);
            } else if (key_len == 1 && p[0] == 'h') {
                out->h_pct = strtof(buf, NULL);
            } else if (key_len == 1 && p[0] == 'p') {
                out->p_hpa = strtof(buf, NULL);
            } else if (key_len == 1 && p[0] == 'g') {
                out->g_ohms = strtof(buf, NULL);
            } else if (key_len == 6 && memcmp(p, "t_chip", 6) == 0) {
                out->t_chip_c = strtof(buf, NULL);
            }
        }

        if (comma == NULL) break;
        p = comma + 1;
    }

    out->valid = true;
    return true;
}

// ---- frame builder ---------------------------------------------------------
//
// Serializes the parsed $ENV into a small JSON-like payload (a fixed layout
// chosen to fit ≤64 bytes), then calls lora_frame_build() with the per-channel
// PSK and an incrementing packet_id.

static size_t encode_env_payload(const at_fwd_env_t *env, uint8_t *out, size_t out_len) {
    int n = snprintf((char *)out, out_len,
        "{\"seq\":%u,\"t\":%.2f,\"h\":%.2f,\"p\":%.2f,\"g\":%.2f,\"tc\":%.2f}",
        (unsigned)env->seq, env->t_c, env->h_pct, env->p_hpa, env->g_ohms, env->t_chip_c);
    if (n < 0) return 0;
    if ((size_t)n >= out_len) return 0;
    return (size_t)n;
}

bool at_fwd_build_frame(const at_fwd_env_t *env,
                        uint32_t packet_id,
                        const uint8_t *psk,
                        uint8_t *out_bytes, size_t out_buf_len,
                        size_t *out_len) {
    if (env == NULL || !env->valid || psk == NULL) return false;

    uint8_t payload[LORA_FRAME_MAX_PAYLOAD];
    size_t plen = encode_env_payload(env, payload, sizeof(payload));
    if (plen == 0) return false;

    lora_frame_input_t in = {
        .dst          = LORA_DEFAULT_DST_ADDR,
        .src          = LORA_DEFAULT_SRC_ADDR,
        .channel_idx  = LORA_DEFAULT_CHANNEL,
        .hop_limit    = AT_FWD_DEFAULT_HOP_LIMIT,
        .want_ack     = AT_FWD_DEFAULT_WANT_ACK,
        .packet_id    = packet_id,
        .payload      = payload,
        .payload_len  = plen,
        .psk          = psk,
    };
    lora_frame_output_t out;
    if (!lora_frame_build(&in, out_bytes, out_buf_len, &out)) return false;
    *out_len = out.len;
    return true;
}

// ---- forwarder tick --------------------------------------------------------
//
// Polls SENSOR_UART byte-by-byte, accumulates a line, parses on '\n'.
// In RADIO_SILENT=0 builds, also sends AT+SEND=<hex> on HAT_UART and reads
// back the OK / ERROR response.

static char line_buf[AT_FWD_MAX_LINE_LEN];
static size_t line_pos = 0;

static uint32_t frames_parsed = 0;
static uint32_t frames_sent   = 0;
static uint32_t parse_errors  = 0;
static uint32_t send_errors   = 0;

void at_fwd_tick(uint32_t *packet_id) {
    if (packet_id == NULL) return;

    while (uart_is_readable(SENSOR_UART) && line_pos < sizeof(line_buf) - 1) {
        int ch = uart_getc(SENSOR_UART);
        if (ch == '\n') {
            line_buf[line_pos] = '\0';
            at_fwd_env_t env;
            if (at_fwd_parse_env(line_buf, line_pos, &env) && env.valid) {
                frames_parsed++;
                uint8_t frame[LORA_FRAME_MAX_BYTES];
                size_t  frame_len = 0;
                if (at_fwd_build_frame(&env, *packet_id, LORA_PSK,
                                       frame, sizeof(frame), &frame_len)) {
#if !RADIO_SILENT
                    char at_line[AT_FWD_MAX_HEX_FRAME + 32];
                    size_t at_len = at_format_send(at_line, sizeof(at_line),
                                                   frame, frame_len);
                    if (at_len > 0) {
                        uart_puts(HAT_UART, at_line);
                        // Spin briefly waiting for OK/ERROR. The HAT echoes
                        // back its response on the same UART; for P1 we just
                        // block here until '\n' (or a short timeout) and
                        // accept whatever the HAT sends. Real bidirectional
                        // state machine is deferred until the AT spec lands.
                        uint32_t spin = 0;
                        bool got_line = false;
                        while (spin++ < 200000) {
                            if (uart_is_readable(HAT_UART)) {
                                int rc = uart_getc(HAT_UART);
                                if (rc == '\n') { got_line = true; break; }
                            }
                        }
                        if (got_line) {
                            frames_sent++;
                            (*packet_id)++;
                        } else {
                            send_errors++;
                        }
                    } else {
                        send_errors++;
                    }
#else
                    // Silent mode: parse and build the frame, but don't TX.
                    // Increment the parsed counter only (already done above);
                    // packet_id stays at zero so a future TX with a real PSK
                    // starts from 0.
                    (void)frame;
                    (void)frame_len;
#endif
                } else {
                    parse_errors++;
                }
            } else {
                parse_errors++;
            }
            line_pos = 0;
        } else if (ch != '\r') {
            line_buf[line_pos++] = (char)ch;
        }
    }

    // Overflow: drop the line.
    if (line_pos >= sizeof(line_buf) - 1) {
        line_pos = 0;
        parse_errors++;
    }
}

void at_fwd_print_stats(void) {
    printf("at_fwd: parsed=%u sent=%u parse_err=%u send_err=%u\r\n",
           (unsigned)frames_parsed, (unsigned)frames_sent,
           (unsigned)parse_errors, (unsigned)send_errors);
}
