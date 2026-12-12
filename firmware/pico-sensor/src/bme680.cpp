#include "bme680.h"
#include <stdio.h>
#include <string.h>

// Register map from BST-BME680-DS002.
#define BME680_REG_CHIP_ID      0xD0
#define BME680_REG_RESET       0xE0
#define BME680_REG_STATUS      0xF3
#define BME680_REG_CTRL_HUM    0xF2
#define BME680_REG_CTRL_MEAS   0x74
#define BME680_REG_CTRL_GAS_1  0x71
#define BME680_REG_CTRL_GAS_0  0x70
#define BME680_REG_CONFIG      0x75
#define BME680_REG_MEAS_STATUS 0x1D

static int bme680_soft_reset(i2c_inst_t *bus, uint8_t addr) {
    uint8_t cmd[2] = { BME680_REG_RESET, 0xB6 };
    int ret = i2c_write_blocking(bus, addr, cmd, 2, false);
    if (ret < 0) return ret;
    sleep_ms(2);
    return 0;
}

static bool probe_chip_id(i2c_inst_t *bus, uint8_t addr) {
    uint8_t reg = BME680_REG_CHIP_ID;
    uint8_t chip_id = 0;
    int r = i2c_write_blocking(bus, addr, &reg, 1, true);
    if (r < 0) return false;
    r = i2c_read_blocking(bus, addr, &chip_id, 1, false);
    if (r < 0) return false;
    return chip_id == BME680_CHIP_ID;
}

static int write_reg(i2c_inst_t *bus, uint8_t addr, uint8_t reg, uint8_t val) {
    uint8_t buf[2] = { reg, val };
    return i2c_write_blocking(bus, addr, buf, 2, false);
}

static int read_regs(i2c_inst_t *bus, uint8_t addr, uint8_t reg, uint8_t *out, size_t n) {
    int r = i2c_write_blocking(bus, addr, &reg, 1, true);
    if (r < 0) return r;
    return i2c_read_blocking(bus, addr, out, n, false);
}

static bool read_calibration(bme680_t *dev) {
    uint8_t buf[32];

    // Temperature: par_t1 at 0xE9,0x8A; par_t2 at 0x8B,0x8C; par_t3 at 0x8D.
    if (read_regs(dev->bus, dev->address, 0xE9, buf, 2) < 0) return false;
    dev->par_t1 = (uint16_t)buf[0] | ((uint16_t)buf[1] << 8);

    if (read_regs(dev->bus, dev->address, 0x8A, buf, 4) < 0) return false;
    dev->par_t2 = (int16_t)buf[0] | ((int16_t)buf[1] << 8);
    dev->par_t3 = (int8_t)buf[2];

    // Pressure: par_p1 at 0x8E,0x8F; par_p2 at 0x90,0x91; par_p3 at 0x92;
    // par_p4 at 0x93,0x94; par_p5 at 0x95,0x96; par_p6 at 0x97; par_p7 at 0x98;
    // par_p8 at 0x99,0x9A; par_p9 at 0x9B,0x9C; par_p10 at 0x9D.
    if (read_regs(dev->bus, dev->address, 0x8E, buf, 16) < 0) return false;
    dev->par_p1 = (uint16_t)buf[0] | ((uint16_t)buf[1] << 8);
    dev->par_p2 = (int16_t)buf[2] | ((int16_t)buf[3] << 8);
    dev->par_p3 = (int8_t)buf[4];
    dev->par_p4 = (int16_t)buf[5] | ((int16_t)buf[6] << 8);
    dev->par_p5 = (int16_t)buf[7] | ((int16_t)buf[8] << 8);
    dev->par_p6 = (int8_t)buf[9];
    dev->par_p7 = (int8_t)buf[10];
    dev->par_p8 = (int16_t)buf[11] | ((int16_t)buf[12] << 8);
    dev->par_p9 = (int16_t)buf[13] | ((int16_t)buf[14] << 8);
    dev->par_p10 = (uint8_t)buf[15];

    // Humidity: par_h1 at 0xA1, 0xA2&0x0F; par_h2 at 0xA2&0xF0, 0xA3;
    // par_h3 at 0xA4; par_h4 at 0xA5; par_h5 at 0xA6;
    // par_h6 at 0xA7; par_h7 at 0xA8.
    if (read_regs(dev->bus, dev->address, 0xA1, buf, 8) < 0) return false;
    dev->par_h1 = (uint16_t)buf[0] | ((uint16_t)(buf[1] & 0x0F) << 8);
    dev->par_h2 = (uint16_t)((buf[1] & 0xF0) << 4) | (uint16_t)buf[2];
    dev->par_h3 = (int8_t)buf[3];
    dev->par_h4 = (int8_t)buf[4];
    dev->par_h5 = (int8_t)buf[5];
    dev->par_h6 = (int8_t)buf[6];
    dev->par_h7 = (int8_t)buf[7];

    // Gas heater calibration deferred (heater is disabled in this driver).
    dev->par_g1 = 0; dev->par_g2 = 0; dev->par_g3 = 0;
    dev->par_g4 = 0; dev->par_g5 = 0; dev->par_g6 = 0;
    dev->par_g7 = 0; dev->par_g8 = 0; dev->par_g9 = 0;
    dev->par_g10 = 0; dev->par_g11 = 0;
    dev->par_t2_4 = 0; dev->par_g2_4 = 0;

    dev->t_fine = 0;
    return true;
}

bool bme680_init(bme680_t *dev, i2c_inst_t *bus, uint8_t address) {
    memset(dev, 0, sizeof(*dev));
    dev->bus = bus;
    dev->address = address;

    if (!probe_chip_id(bus, address)) {
        return false;
    }
    if (bme680_soft_reset(bus, address) < 0) {
        return false;
    }
    if (!read_calibration(dev)) {
        return false;
    }

    // Configure forced-mode: oversampling ×1 for T, P, H. Heater off.
    write_reg(bus, address, BME680_REG_CTRL_HUM,  0x01);  // osrs_h = 1
    write_reg(bus, address, BME680_REG_CTRL_MEAS, 0x01);  // osrs_t = 1, osrs_p = 1, mode = forced
    write_reg(bus, address, BME680_REG_CONFIG,    0x00);  // IIR filter off
    write_reg(bus, address, BME680_REG_CTRL_GAS_1, 0x00); // run_gas = 0
    write_reg(bus, address, BME680_REG_CTRL_GAS_0, 0x00); // nb_conv = 0

    return true;
}

// Compensation from BST-BME680-DS002 §4.2.3.
static int32_t compensate_temperature(uint32_t adc_t, bme680_t *d) {
    int64_t var1 = ((int64_t)adc_t >> 3) - ((int64_t)d->par_t1 << 1);
    int64_t var2 = (var1 * (int64_t)d->par_t2) >> 11;
    int64_t var3 = ((var1 >> 13) * (var1 >> 13) * (int64_t)d->par_t3) >> 12;
    int64_t t_fine = var2 + var3;
    d->t_fine = (int32_t)t_fine;
    return (int32_t)((t_fine * 5 + 128) >> 10);
}

static uint32_t compensate_pressure(uint32_t adc_p, bme680_t *d) {
    int32_t t_fine = d->t_fine;
    int64_t var1 = ((int64_t)t_fine >> 1) - 64000;
    int64_t var2 = (((var1 >> 2) * (var1 >> 2)) >> 11) * (int64_t)d->par_p6;
    var2 = var2 + ((var1 * (int64_t)d->par_p5) << 1);
    var2 = (var2 >> 2) + ((int64_t)d->par_p4 << 16);
    var1 = (((d->par_p3 * ((var1 >> 2) * (var1 >> 2)) >> 13) +
             ((int64_t)d->par_p2 * var1) >> 1) >> 18) + ((int64_t)d->par_p1 << 4);
    var1 = ((1073741824LL - var1 + (var2 >> 3)) * (uint32_t)d->par_p1) >> 15;
    uint32_t p = (uint32_t)(((int64_t)((uint32_t)1 << 31) - var1 + var2) >> 15);
    var1 = (int64_t)(p >> 3) * (int64_t)d->par_p8;
    var1 = ((var1 + ((int64_t)d->par_p7 * (p >> 1)) >> 2) >> 2) +
           (int64_t)(d->par_p6 << 10);
    var2 = (int64_t)(p >> 1) * (int64_t)d->par_p9;
    var2 = ((var2 + (int64_t)d->par_p10 * (p >> 4)) >> 1) >> 5;
    return (uint32_t)p + (uint32_t)((var1 + var2 - ((int64_t)16 << 20)) >> 4);
}

static uint32_t compensate_humidity(uint32_t adc_h, bme680_t *d) {
    int32_t t_fine = d->t_fine;
    int32_t var1 = (int32_t)adc_h - ((int32_t)d->par_h1 << 4);
    int32_t var2 = ((int32_t)d->par_h2 * var1) >> 10;
    int32_t var3 = ((var1 >> 4) * (var1 >> 4)) >> 10;
    int32_t var4 = ((int32_t)d->par_h3 * var3) >> 10;
    int32_t h = var2 + ((var4 + ((int32_t)d->par_h4 << 7)) >> 4);
    h = (h << 8) + ((int32_t)d->par_h5 * t_fine);
    h = ((h / 25) + ((int32_t)d->par_h7 * ((t_fine / 100) * (t_fine / 100) >> 14)) >> 4) +
        ((int32_t)d->par_h6 << 23);
    return ((h >> 15) * (h >> 15)) >> 31;
}

bool bme680_read(bme680_t *dev, bme680_sample_t *out) {
    // Trigger forced-mode.
    uint8_t ctrl_meas;
    if (read_regs(dev->bus, dev->address, BME680_REG_CTRL_MEAS, &ctrl_meas, 1) < 0) return false;
    ctrl_meas = (ctrl_meas & 0xFC) | 0x01;
    if (write_reg(dev->bus, dev->address, BME680_REG_CTRL_MEAS, ctrl_meas) < 0) return false;

    // Wait for completion (~5 ms typical).
    absolute_time_t deadline = delayed_by_ms(get_absolute_time(), 20);
    uint8_t status;
    do {
        if (time_reached(deadline)) return false;
        if (read_regs(dev->bus, dev->address, BME680_REG_MEAS_STATUS, &status, 1) < 0) return false;
    } while ((status & 0x80) != 0);

    // Read ADC: registers 0x1D..0x26 (T, P, H).
    uint8_t data[10];
    if (read_regs(dev->bus, dev->address, BME680_REG_MEAS_STATUS, data, sizeof(data)) < 0) return false;

    uint32_t adc_t = ((uint32_t)data[0] << 12) | ((uint32_t)data[1] << 4) | ((data[2] >> 4) & 0x0F);
    uint32_t adc_p = ((uint32_t)data[3] << 12) | ((uint32_t)data[4] << 4) | ((data[5] >> 4) & 0x0F);
    uint32_t adc_h = ((uint32_t)data[6] << 8) | data[7];

    int32_t t_raw = compensate_temperature(adc_t, dev);
    uint32_t p_raw = compensate_pressure(adc_p, dev);
    uint32_t h_raw = compensate_humidity(adc_h, dev);

    out->temperature_c = (float)t_raw / 5120.0f;
    out->pressure_hpa = (float)p_raw / 256.0f;
    out->humidity_pct = (float)h_raw / 1024.0f;
    out->gas_resistance_ohms = -1.0f;  // gas heater disabled

    return true;
}