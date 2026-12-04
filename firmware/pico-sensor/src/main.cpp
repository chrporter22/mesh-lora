#include <stdio.h>
#include "pico/stdlib.h"
#include "hardware/i2c.h"

#define I2C_BAUD 400000
#define I2C_SDA 4
#define I2C_SCL 5

// Pico B pin map (full GPIO map in
// .ai/decisions/lorawan-mesh/2026-12-03--gpio-map.md):
//   GP0  UART0 TX  -> Pico A GP4 (sensor data out)
//   GP4  I2C0 SDA  -> BME680 SDA
//   GP5  I2C0 SCL  -> BME680 SCL
//   GP25 built-in LED (status blink)
//   VBUS / 3V3_OUT / GND on the breadboard rails.

#define SENSOR_UART_TX_PIN 0

int main() {
    stdio_usb_init();
    printf("\r\npico-sensor v0.1.0-DEV fw=BME680-i2c\r\n");

    i2c_init(i2c0, I2C_BAUD);
    gpio_set_function(I2C_SDA, GPIO_FUNC_I2C);
    gpio_set_function(I2C_SCL, GPIO_FUNC_I2C);
    gpio_pull_up(I2C_SDA);
    gpio_pull_up(I2C_SCL);

    // UART0 TX reserved for the $ENV,... line emitter (next subtask).
    // Setting function here pins the GPIO so the BME680 driver can't
    // accidentally reassign it.
    gpio_set_function(SENSOR_UART_TX_PIN, GPIO_FUNC_UART);

    printf("I2C initialized: SDA=GP%d, SCL=GP%d, baud=%u\r\n", I2C_SDA, I2C_SCL, I2C_BAUD);

    while (true) {
        tight_loop_contents();
    }
}