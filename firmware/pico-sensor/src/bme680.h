#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "hardware/i2c.h"

// Bosch BME680 — environmental sensor (T/H/P + gas resistance VOC).
//
// Datasheet: BST-BME680-DS002 (revision 1.4 or later).
// Adafruit breakout default address: 0x77; SDO strapped low → 0x76 (PRD §11 R2).
// IAQ (Bosch proprietary index) is NOT computed on-Pico — it lives in apps/ml
// (P2). The Pico emits raw T, H, P, gas-resistance; apps/ml enriches.

#define BME680_I2C_ADDR_PRIMARY   0x77
#define BME680_I2C_ADDR_SECONDARY 0x76
#define BME680_CHIP_ID            0x61

typedef struct {
    i2c_inst_t *bus;
    uint8_t address;

    // Calibration (read from chip at init; see datasheet §4.2.2).
    uint16_t par_t1;
    int16_t  par_t2, par_t3;
    uint16_t par_p1;
    int16_t  par_p2, par_p3, par_p4, par_p5, par_p6, par_p7, par_p8, par_p9;
    uint8_t  par_p10;
    uint16_t par_h1, par_h3, par_h4, par_h5, par_h7;
    int8_t   par_h2, par_h6;
    int8_t   par_g1, par_g2, par_g3;
    uint16_t par_g4, par_g5;
    int8_t   par_g6, par_g7, par_g8;
    uint8_t  par_g9;
    uint16_t par_g10, par_g11;
    int8_t   par_t2_4, par_g2_4;

    int32_t t_fine;  // shared intermediate, see datasheet §4.2.3
} bme680_t;

typedef struct {
    float temperature_c;
    float humidity_pct;
    float pressure_hpa;
    float gas_resistance_ohms;
} bme680_sample_t;

// Probe the device at the given address. Returns true on a successful chip-ID
// read AND successful soft-reset + calibration load. After this call the
// sensor is configured for forced-mode, single-shot reads.
bool bme680_init(bme680_t *dev, i2c_inst_t *bus, uint8_t address);

// Take one forced-mode measurement. Returns false on I2C failure.
// On success, fields in `out` are populated.
bool bme680_read(bme680_t *dev, bme680_sample_t *out);
