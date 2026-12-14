#include <stdio.h>
#include "pico/stdlib.h"
#include "hardware/i2c.h"

#include "../../radio_silent.h"
#include "bme680.h"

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
#define LED_PIN 25
#define SAMPLE_PERIOD_MS 1000

int main() {
    stdio_usb_init();
    printf("\r\npico-sensor v0.1.0-DEV fw=BME680-i2c mode=%s\r\n",
           RADIO_SILENT ? "radio-silent" : "TX-ENABLED");

    i2c_init(i2c0, I2C_BAUD);
    gpio_set_function(I2C_SDA, GPIO_FUNC_I2C);
    gpio_set_function(I2C_SCL, GPIO_FUNC_I2C);
    gpio_pull_up(I2C_SDA);
    gpio_pull_up(I2C_SCL);

    // UART0 TX reserved for the $ENV,... line emitter.
    // Setting function here pins the GPIO so the BME680 driver can't
    // accidentally reassign it.
    gpio_set_function(SENSOR_UART_TX_PIN, GPIO_FUNC_UART);
    uart_init(uart0, 921600);

    gpio_init(LED_PIN);
    gpio_set_dir(LED_PIN, GPIO_OUT);

    printf("I2C initialized: SDA=GP%d, SCL=GP%d, baud=%u\r\n", I2C_SDA, I2C_SCL, I2C_BAUD);
    printf("UART0 TX: GP%d baud=921600 ($ENV lines)\r\n", SENSOR_UART_TX_PIN);

    bme680_t sensor;
    if (!bme680_init(&sensor, i2c0, BME680_I2C_ADDR_PRIMARY)) {
        printf("BME680 not found at 0x%02X, trying 0x%02X\r\n",
               BME680_I2C_ADDR_PRIMARY, BME680_I2C_ADDR_SECONDARY);
        if (!bme680_init(&sensor, i2c0, BME680_I2C_ADDR_SECONDARY)) {
            printf("BME680 not found at either address; halting.\r\n");
            while (true) {
                gpio_put(LED_PIN, 1);
                sleep_ms(100);
                gpio_put(LED_PIN, 0);
                sleep_ms(100);
            }
        }
    }
    printf("BME680 ready at 0x%02X\r\n", sensor.address);

    uint32_t seq = 0;
    bme680_sample_t sample;
    absolute_time_t next = delayed_by_ms(get_absolute_time(), SAMPLE_PERIOD_MS);

    while (true) {
        if (bme680_read(&sensor, &sample)) {
            char line[96];
            int n = snprintf(line, sizeof(line),
                             "$ENV,seq=%u,t=%.2f,h=%.2f,p=%.1f,g=%.0f,t_chip=%.2f\r\n",
                             (unsigned)seq,
                             sample.temperature_c,
                             sample.humidity_pct,
                             sample.pressure_hpa,
                             sample.gas_resistance_ohms,
                             sample.temperature_c);
            if (n > 0) {
                uart_write_blocking(uart0, (const uint8_t *)line, (size_t)n);
                if ((seq & 0x07) == 0) {
                    printf("tx: %s", line);
                }
                gpio_put(LED_PIN, 1);
            }
        } else {
            printf("BME680 read failed (seq=%u)\r\n", (unsigned)seq);
            gpio_put(LED_PIN, 0);
        }
        sleep_until(next);
        next = delayed_by_ms(next, SAMPLE_PERIOD_MS);
        gpio_put(LED_PIN, 0);
        seq++;
    }
}