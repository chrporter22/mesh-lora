#pragma once

#include "hardware/uart.h"

// Breadboard SX1262 HAT (X003WZ16UJ, STM32WLE5) is wired per docs/PRD.md §11 R1
// Option 2: HAT sits on a 2×20 female header; 4 wires go to Pico A.
//
//   HAT 5V   -> Pico VBUS   (5 V supply; HAT has its own 3.3 V regulator)
//   HAT GND  -> Pico GND
//   HAT TX   -> Pico GP1    (Pico reads AT responses)
//   HAT RX   -> Pico GP0    (Pico sends AT commands)
//
// The on-board STM32WLE5 listens for AT commands; pico-tx is a thin
// forwarder between Pico B (sensor, NMEA-style $ENV lines) and the HAT.
//
// Full GPIO map (both Picos, all signals) lives in
// .ai/decisions/lorawan-mesh/2026-12-03--gpio-map.md.

// UART used to talk to the HAT.
#define HAT_UART        uart0
#define HAT_UART_TX_PIN 0
#define HAT_UART_RX_PIN 1

// UART used to receive $ENV lines from Pico B (the sensor Pico).
// Per PRD §10 Phase 1 the sensor ↔ TX link is on UART1.
// Pico B GP0 → Pico A GP4 (per GPIO map decision).
#define SENSOR_UART        uart1
#define SENSOR_UART_TX_PIN 5
#define SENSOR_UART_RX_PIN 4
#define SENSOR_UART_BAUD   921600

// WaveShare HAT AT command protocol:
// - baud is whatever the on-board STM32 ships with (typical: 9600 or 115200);
//   it is part of the open sub-questions tracked in the architecture-decisions
//   file. The constant below is a placeholder until the AT spec is read.
#define HAT_UART_BAUD 115200
