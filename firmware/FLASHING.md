# Flashing the firmware on the Pico 2W

Step-by-step runbook for building and flashing `firmware/pico-sensor/` and
`firmware/pico-tx/` onto the two Raspberry Pi Pico 2W boards in the P1
breadboard bring-up. Default build is **`RADIO_SILENT=1`** (no HAT needed;
both Picos exercise their banner + parse path over USB-CDC). Production
build instructions (real PSK, HAT required) are at the bottom.

For source-of-truth wiring and protocol details see:

- [`../docs/PRD.md` §5 — Radio protocol](../docs/PRD.md)
- [`../docs/PRD.md` §14 — Pico firmware flashing](../docs/PRD.md) (PRD's terse version)
- [`.ai/decisions/lorawan-mesh/2026-12-03--gpio-map.md`](../.ai/decisions/lorawan-mesh/2026-12-03--gpio-map.md) — GPIO assignments
- [`.ai/decisions/lorawan-mesh/2026-12-04--radio-silent-flag.md`](../.ai/decisions/lorawan-mesh/2026-12-04--radio-silent-flag.md) — `RADIO_SILENT` rationale

## Prerequisites

**Hardware**

- 2× Raspberry Pi Pico 2W (one labelled "B / sensor", one labelled "A / TX")
- 1× Adafruit BME680 breakout
- 1× WaveShare SX1262 LoRaWAN/GNSS HAT (X003WZ16UJ) — only for the production build; **do not power it for the default silent build**
- Breadboard + jumper wires
- 2× USB-C cables with data lines (not charge-only)
- Host machine running Linux (the toolchain container targets Linux x86_64)

**Software on the host**

- Docker Engine + Compose v2 (verified with `docker compose version`)
- `picocom` (or `minicom`) for the USB-CDC serial console
- User is in the `docker` group, OR can `sudo` for the flash step (UF2 mount is a plain `cp` and only needs write access to `/media/$USER/RPI-RP2/`)

## Wiring checklist

Do this before powering anything. The full GPIO map lives in the decision file
linked above; this is the bench-only quick reference.

### Pico B (sensor)

| Pin | Signal | Goes to |
|---|---|---|
| GP0 | UART0 TX | Pico A GP4 (one-way `$ENV,…` data) |
| GP4 | I2C0 SDA | BME680 SDA |
| GP5 | I2C0 SCL | BME680 SCL |
| GP25 | built-in LED | (on-board status blink) |
| VBUS | USB 5 V in | host USB (the host USB powers this Pico) |
| 3V3_OUT | 3.3 V out | BME680 VIN |
| GND | ground | breadboard rail |

### Pico A (TX)

| Pin | Signal | Goes to |
|---|---|---|
| GP0 | UART0 TX | HAT RX (production build only) |
| GP1 | UART0 RX | HAT TX (production build only) |
| GP4 | UART1 RX | Pico B GP0 (sensor data in) |
| GP5 | — | unused, reserved (would be UART1 TX for a future sensor-echo path) |
| GP25 | built-in LED | on-board (status blink, TX done in production) |
| VBUS | USB 5 V in | host USB; also feeds the HAT 5 V pin in the production build |
| GND | ground | breadboard rail (shared with Pico B) |

**Cross-overs**

| From | To | Purpose |
|---|---|---|
| Pico B GP0 | Pico A GP4 | `$ENV,…` lines, **921600 baud** |
| Pico B GND | Pico A GND | common ground |

### Power sequencing (default silent build)

1. Connect both Picos to the host via USB-C (data-capable cables).
2. Connect the sensor cross-over (GP0 ↔ GP4, GND ↔ GND) between the two Picos.
3. **Do not** power the HAT. The default build refuses to touch the HAT UART and prints `RADIO_SILENT=1: HAT UART not initialized`.

### Power sequencing (production build)

1. Power the HAT via Pico A's VBUS (HAT 5V ↔ Pico A VBUS, HAT GND ↔ Pico A GND).
2. Confirm the HAT is not responding to AT before flashing Pico A — if you can't hear the HAT echo over a USB-serial adapter on Pico A's UART0, fix the wiring before flashing.

## Build (in Docker)

All builds run inside the `pico-build` container per the `docker-testing`
skill. No host toolchain installs.

```bash
cd /path/to/mesh-lora

# one-time: build the toolchain image (Pico SDK 2.0.0, ARM toolchain, cmake 3.31.6)
docker compose build pico-build

# build both firmwares. Outputs are written to firmware/<x>/build/.
docker compose run --rm pico-build firmware/pico-sensor
docker compose run --rm pico-build firmware/pico-tx
```

Outputs you should see:

```
firmware/pico-sensor/build/pico_sensor.uf2
firmware/pico-tx/build/pico_tx.uf2
```

Sanity-check the build is linking the float printf (this is the silent bug
fixed on 2026-12-13 — without the flag, sensor values print as `0.00`):

```bash
docker compose run --rm pico-build firmware/pico-sensor   # re-run if needed
docker compose run --rm pico-build firmware/pico-tx
# if the rebuild succeeds, the link flag is wired
```

## Flash (UF2 drag-and-drop)

The Pico 2W ships with a BOOTROM that exposes a FAT filesystem over USB when
BOOTSEL is held at power-on. The UF2 file is just copied onto that drive and
the Pico reboots into the new firmware.

### Flash Pico B (sensor)

1. Unplug Pico B from USB.
2. Hold the **BOOTSEL** button on Pico B.
3. While holding BOOTSEL, plug the USB-C cable back into the host.
4. Release BOOTSEL. The Pico enumerates as a mass-storage drive named `RPI-RP2`.
5. Copy the UF2:

   ```bash
   cp firmware/pico-sensor/build/pico_sensor.uf2 /media/$USER/RPI-RP2/
   ```

6. The drive disappears as the Pico reboots into the new firmware.

### Flash Pico A (TX)

Repeat the same six steps with `firmware/pico-tx/build/pico_tx.uf2`.

## Verify

Plug each Pico into a separate USB port (or unplug one while you read the
other). Each Pico enumerates as a USB-CDC serial device — `/dev/ttyACM0` for
the first, `/dev/ttyACM1` for the second, on Linux. The order depends on
which USB port you plugged in first; the banner tells you which firmware is
running.

### Pico B (sensor) banner

```bash
picocom /dev/ttyACM0 -b115200
```

Expected on a successful boot:

```
pico-sensor v0.1.0-DEV fw=BME680-i2c mode=radio-silent
I2C initialized: SDA=GP4, SCL=GP5, baud=400000
UART0 TX: GP0 baud=921600 ($ENV lines)
BME680 ready at 0x77
```

Then roughly once per second:

```
$ENV,seq=0,t=21.34,h=44.10,p=1013.2,g=12345.00,t_chip=21.34
$ENV,seq=1,t=21.36,h=44.08,p=1013.2,g=12300.00,t_chip=21.36
...
```

(The values are whatever your bench environment reads. If every value is
`0.00`, the build did not link `-u _printf_float` — see
[Troubleshooting](#troubleshooting).)

Every eighth line is also echoed to USB-CDC as `tx: $ENV,...` so you can
confirm the bytes are leaving the Pico on its GP0 UART0 TX.

### Pico A (TX) banner

```bash
picocom /dev/ttyACM1 -b115200
```

Expected on a successful boot:

```
pico-tx v0.1.0-DEV fw=AT-forwarder mode=radio-silent
PSK: PLACEHOLDER (all zeros) — set LORA_PSK_HEX=<64 hex> at build time.
RADIO_SILENT=1: HAT UART not initialized, HAT pins held FUNC_NULL.
Do not power the HAT in this build.
Sensor UART: uart1 tx=GP5 rx=GP4 baud=921600
Frame module compiled: max payload=64, total overhead=44
Forwarder: $ENV -> frame -> AT+SEND=<hex> on HAT UART
Forwarder gated by RADIO_SILENT=1 (parse runs, TX skipped when 1)
```

Then once every 5 seconds:

```
at_fwd: parsed=N sent=0 parse_err=0 send_err=0
```

`parsed` counts up by one every time Pico B emits a `$ENV` line. `sent=0`
is expected in silent mode — the parse path runs but the HAT UART is held
in `FUNC_NULL`.

### End-to-end silent-mode check (no HAT)

With both Picos powered and the cross-over wired, the TX Pico's
`at_fwd: parsed=N` counter should increment once per second, matching Pico
B's `$ENV` emission rate. If it stays at zero, the cross-over is wrong —
see [Troubleshooting](#troubleshooting).

## Production build (real PSK, HAT powered)

When you're ready to energize the air:

1. Generate a real PSK (do not commit the value):

   ```bash
   head -c 32 /dev/urandom | xxd -p -c 32
   ```

   Store it in Vault under `secret/lora/channel/0/psk` (per
   `.ai/decisions/lorawan-mesh/2026-12-04--private-channel-design.md`). For
   the local dev build, paste the hex into the build command — never into a
   file in the repo.

2. Rebuild `pico-tx` with the PSK and `RADIO_SILENT=0`:

   ```bash
   LORA_PSK_HEX=<64 hex chars> RADIO_SILENT=0 \
       docker compose run --rm pico-build firmware/pico-tx
   ```

   Banner changes to `mode=TX-ENABLED` and `PSK: loaded (N non-zero bytes)`
   where `N` is the actual count of non-zero bytes in the key (typically 32).

3. Reflash Pico A (`cp firmware/pico-tx/build/pico_tx.uf2 /media/$USER/RPI-RP2/`).

4. Power the HAT (HAT 5V ↔ Pico A VBUS, HAT GND ↔ Pico A GND). Do not change
   the Pico B firmware — it stays in silent-mode-compatible build because it
   never touches the radio.

5. Watch the AT echo on Pico A's USB-CDC:

   ```
   AT+SEND=...
   OK
   ```

   Each `OK` increments `at_fwd: sent=N`. Frames are now on the air.

## Troubleshooting

| Symptom | Likely cause | Fix |
|---|---|---|
| Pico not detected as `RPI-RP2` mass storage | USB cable is charge-only | swap for a data-capable cable |
| `RPI-RP2` drive doesn't appear after holding BOOTSEL | BOOTSEL not held long enough, or already booted | power-cycle with BOOTSEL held for the entire plug-in |
| `BME680 not found at either address; halting` | I2C wiring or address strap wrong | check SDA/SCL; the driver tries `0x77` then `0x76` — if your breakout is SDO-low it should be `0x76` |
| Every sensor value is `0.00` | build did not link `-u _printf_float` (fixed 2026-12-13; only affects pre-fix builds) | rebuild via `docker compose run --rm pico-build firmware/pico-sensor` after pulling the latest |
| `at_fwd: parsed=0` on Pico A but Pico B is emitting `$ENV` lines | sensor cross-over wrong (TX/RX swapped or wrong pins) | verify Pico B GP0 → Pico A GP4; both at 921600 baud |
| `at_fwd: parse_err` keeps incrementing | baud mismatch or Pico B's UART is at a different rate | confirm Pico B is running the post-2026-12-13 firmware that emits at 921600 |
| HAT not responding to AT on the production build | UART TX/RX swapped on the HAT side, or baud wrong | swap the two UART wires (HAT TX ↔ Pico A GP1, HAT RX ↔ Pico A GP0); confirm baud matches `HAT_UART_BAUD` in `firmware/pico-tx/src/uart_config.h` |
| `picocom` exits immediately on `/dev/ttyACM0` | Pico B not enumerated yet (or in BOOTSEL mode) | unplug, hold BOOTSEL, replug — but only if you want to reflash, otherwise just replug normally |
| `cp: cannot stat '/media/$USER/RPI-RP2/'` | Pico not in BOOTSEL mode | see the BOOTSEL instructions above |

## Re-flash flow

Manual re-flash via USB each time. No OTA, no remote push. Version bumps are
tracked in `firmware/<x>/CHANGELOG.md` and `PROJECT_VERSION` in
`firmware/<x>/CMakeLists.txt`.
