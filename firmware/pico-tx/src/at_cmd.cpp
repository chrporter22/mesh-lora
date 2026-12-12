#include "at_cmd.h"
#include "lora_frame.h"
#include <string.h>
#include <stdio.h>

bool at_resp_match(const char *line, size_t line_len, const char *pattern) {
    size_t plen = strlen(pattern);
    if (plen == 0) return line_len == 0;
    if (line_len < plen) return false;
    return memcmp(line, pattern, plen) == 0;
}

bool at_frame_to_hex(const uint8_t *frame_bytes, size_t frame_len,
                     char *out_hex, size_t out_hex_len) {
    if (frame_len == 0) {
        if (out_hex_len < 1) return false;
        out_hex[0] = '\0';
        return true;
    }
    if (out_hex_len < (size_t)(2 * frame_len + 1)) return false;
    static const char hex[] = "0123456789abcdef";
    for (size_t i = 0; i < frame_len; i++) {
        out_hex[2*i]     = hex[(frame_bytes[i] >> 4) & 0x0F];
        out_hex[2*i + 1] = hex[frame_bytes[i] & 0x0F];
    }
    out_hex[2*frame_len] = '\0';
    return true;
}

size_t at_format_send(char *out_buf, size_t out_buf_len,
                      const uint8_t *frame_bytes, size_t frame_len) {
    // Need:  "AT+SEND=" + hex(2N) + "\r\n\0"
    size_t prefix_len = strlen(AT_FWD_CMD_SEND_PREFIX);
    size_t suffix_len = 2;  // "\r\n"
    size_t need = prefix_len + 2 * frame_len + suffix_len + 1;
    if (out_buf_len < need) return 0;

    memcpy(out_buf, AT_FWD_CMD_SEND_PREFIX, prefix_len);
    if (!at_frame_to_hex(frame_bytes, frame_len,
                         out_buf + prefix_len,
                         out_buf_len - prefix_len)) {
        return 0;
    }
    size_t total = prefix_len + 2 * frame_len;
    out_buf[total++] = '\r';
    out_buf[total++] = '\n';
    out_buf[total] = '\0';
    return total;
}
