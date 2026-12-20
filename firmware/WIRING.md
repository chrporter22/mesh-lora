# Hardware wiring — breadboard

> Prerequisites: Two Pico 2W boards, one WaveShare SX1262 LoRaWAN HAT, one Adafruit BME680 breakout, breadboard, jumper wires, two USB-C data cables, laptop with USB port.

## Overview

| Pico | Role | Powers |
|------|------|--------|
| Pico B (left) | Sensor — reads BME680, emits `$ENV,...` on UART | USB |
| Pico A (right) | TX — forwards sensor data to HAT, HAT to air | USB + HAT |

## Flash firmware (from laptop)

The `.uf2` files are already built and gitignored. Copy them to each Pico via terminal.

**Pico B (sensor):**

1. Hold BOOTSEL, plug USB into laptop.
2. Find the device:
   ```bash
   lsblk -o NAME,SIZE,MODEL
   # Look for the Pico (e.g. /dev/sdc)
   ```
3. Copy the UF2:
   ```bash
   sudo mount /dev/sdX1 /mnt
   sudo cp firmware/pico-sensor/build/pico_sensor.uf2 /mnt/
   sync && sudo umount /mnt
   ```
   The Pico reboots automatically.

**Pico A (TX):** repeat with the TX firmware:

```bash
sudo mount /dev/sdX1 /mnt
sudo cp firmware/pico-tx/build/pico_tx.uf2 /mnt/
sync && sudo umount /mnt
```

If you have `udisks2` running (default on most desktops), you can skip `mount` and use `lsblk -o MOUNTPOINTS` to find the auto-mounted path instead.

## Wiring steps

1. **Place Picos.** Put Pico B on the left half of the breadboard, Pico A on the right. Leave a gap between them for jumpers.

2. **Power rail.** Connect Pico B GND to the breadboard ground rail. You'll tap from this rail for everything else.

3. **BME680 power.** Pico B 3V3_OUT → BME680 VIN (red wire).

4. **BME680 I2C.** Pico B GP4 → BME680 SDA. Pico B GP5 → BME680 SCL.

5. **BME680 ground.** BME680 GND → breadboard ground rail (black wire).

6. **Sensor cross-over.** Pico B GP0 (UART0 TX) → Pico A GP4 (UART1 RX). This carries `$ENV,...` lines from sensor to TX board.

7. **Common ground.** Pico B GND rail → Pico A GND rail (black wire).

8. **HAT power.** HAT 5V pin → Pico A VBUS (5V from USB). HAT GND → Pico A GND rail.

9. **HAT UART.** HAT UART RX → Pico A GP0. HAT UART TX → Pico A GP1.

10. **USB cables.** Plug USB-C into Pico B, then into Pico A. Each Pico shows up as `/dev/ttyACM0` and `/dev/ttyACM1`.

## Verify

Open two serial consoles (115200 baud):

```bash
# Console 1 — sensor
picocom /dev/ttyACM0 -b115200

# Console 2 — TX
picocom /dev/ttyACM1 -b115200
```

Expected output:
- **Pico B** prints `pico-sensor v...` then `$ENV,T=...,H=...,P=...,G=...,IAQ=...` every few seconds.
- **Pico A** prints `pico-tx v...` then AT command echo (e.g., `AT+MASK=0001`).

If you see `$ENV,...` lines appearing in Pico A's console, the cross-over is working.

## Troubleshooting

| Symptom | Fix |
|---------|-----|
| No BME680 data | Check I2C wiring (SDA/SCL). Verify BME680 address is 0x76 or 0x77. |
| No `$ENV,...` in TX console | Verify GP0→GP4 jumper. Check Pico B is actually running (banner visible). |
| HAT not responding | Verify 5V jumper to HAT. Check `dtparam=krnbt=off` on Pi 5 (`/boot/firmware/config.txt`). |

## Next

Once both Picos boot cleanly and you see sensor data in the TX console, proceed to:
- `firmware/FLASHING.md` if you need to re-flash firmware
- `infra/docker-compose.yml` to bring up the Pi-side services