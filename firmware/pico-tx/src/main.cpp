#include <stdio.h>
#include "pico/stdlib.h"
#include "hardware/uart.h"

#include "uart_config.h"

int main() {
    stdio_usb_init();
    printf("\r\npico-tx v0.1.0-DEV fw=AT-forwarder\r\n");
    printf("HAT UART: uart%d tx=GP%d rx=GP%d baud=%u\r\n",
           HAT_UART == uart0 ? 0 : 1, HAT_UART_TX_PIN, HAT_UART_RX_PIN, HAT_UART_BAUD);
    printf("Sensor UART: uart%d tx=GP%d rx=GP%d baud=%u\r\n",
           SENSOR_UART == uart0 ? 0 : 1, SENSOR_UART_TX_PIN, SENSOR_UART_RX_PIN, SENSOR_UART_BAUD);

    uart_init(HAT_UART, HAT_UART_BAUD);
    gpio_set_function(HAT_UART_TX_PIN, GPIO_FUNC_UART);
    gpio_set_function(HAT_UART_RX_PIN, GPIO_FUNC_UART);

    uart_init(SENSOR_UART, SENSOR_UART_BAUD);
    gpio_set_function(SENSOR_UART_TX_PIN, GPIO_FUNC_UART);
    gpio_set_function(SENSOR_UART_RX_PIN, GPIO_FUNC_UART);

    while (true) {
        tight_loop_contents();
    }
}
