#include <stdio.h>
#include <string.h>
#include "pico/stdlib.h"
#include "hardware/uart.h"

#include "uart_config.h"
#include "lora_frame.h"
#include "at_cmd.h"
#include "at_forwarder.h"
#include "../../radio_silent.h"
#include "../../lora_psk.h"

// P1 builds with the all-zero PSK PLACEHOLDER. With RADIO_SILENT=0 (TX
// enabled), the firmware refuses to assemble a frame and prints this string
// at boot. Production builds must set LORA_PSK_HEX=<64 hex chars>.

int main() {
    stdio_usb_init();

    printf("\r\npico-tx v0.1.0-DEV fw=AT-forwarder mode=%s\r\n",
           RADIO_SILENT ? "radio-silent" : "TX-ENABLED");

    if (lora_psk_is_placeholder()) {
        printf("PSK: PLACEHOLDER (all zeros) — set LORA_PSK_HEX=<64 hex> at build time.\r\n");
    } else {
        uint32_t nonzero = 0;
        for (size_t i = 0; i < 32; i++) if (LORA_PSK[i] != 0) nonzero++;
        printf("PSK: loaded (%u non-zero bytes)\r\n", (unsigned)nonzero);
    }

#if RADIO_SILENT
    printf("RADIO_SILENT=1: HAT UART not initialized, HAT pins held FUNC_NULL.\r\n");
    printf("Do not power the HAT in this build.\r\n");
#else
    if (lora_psk_is_placeholder()) {
        printf("REFUSING TO TX: PSK is the all-zero placeholder.\r\n");
        printf("Rebuild with LORA_PSK_HEX=<64 hex> (source: Vault).\r\n");
        while (true) {
            tight_loop_contents();
        }
    }
    printf("HAT UART: uart%d tx=GP%d rx=GP%d baud=%u\r\n",
           HAT_UART == uart0 ? 0 : 1, HAT_UART_TX_PIN, HAT_UART_RX_PIN, HAT_UART_BAUD);
    uart_init(HAT_UART, HAT_UART_BAUD);
    gpio_set_function(HAT_UART_TX_PIN, GPIO_FUNC_UART);
    gpio_set_function(HAT_UART_RX_PIN, GPIO_FUNC_UART);
#endif

    printf("Sensor UART: uart%d tx=GP%d rx=GP%d baud=%u\r\n",
           SENSOR_UART == uart0 ? 0 : 1, SENSOR_UART_TX_PIN, SENSOR_UART_RX_PIN, SENSOR_UART_BAUD);
    uart_init(SENSOR_UART, SENSOR_UART_BAUD);
    gpio_set_function(SENSOR_UART_TX_PIN, GPIO_FUNC_UART);
    gpio_set_function(SENSOR_UART_RX_PIN, GPIO_FUNC_UART);

    printf("Frame module compiled: max payload=%u, total overhead=%u\r\n",
           (unsigned)LORA_FRAME_MAX_PAYLOAD, (unsigned)LORA_FRAME_OVERHEAD);

    printf("Forwarder: $ENV -> frame -> AT+SEND=<hex> on HAT UART\r\n");
    printf("Forwarder gated by RADIO_SILENT=%d (parse runs, TX skipped when 1)\r\n",
           RADIO_SILENT ? 1 : 0);

    uint32_t packet_id = 0;
    absolute_time_t next_stats = make_timeout_time_ms(5000);
    while (true) {
        at_fwd_tick(&packet_id);
        if (time_reached(next_stats)) {
            at_fwd_print_stats();
            next_stats = make_timeout_time_ms(5000);
        }
        tight_loop_contents();
    }
}
