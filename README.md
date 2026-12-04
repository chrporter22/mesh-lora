# Mesh LoRa — LoRaWAN Mesh + Live Drift Detection

A two-node raw-LoRa mesh on US915 with a C++20 radio pipeline, TypeScript real-time dashboard, and a from-scratch ML pipeline (eigen/PCA/Hotelling T² → TF Lite) running on a Pi 5 NVMe. See [`docs/PRD.md`](docs/PRD.md) for full requirements, architecture, and phase plan.

## Quick start (Phase 1)

```bash
# clone and cd
git clone https://github.com/yourorg/mesh-lora.git
cd mesh-lora

# verify docker is running
docker compose version   # must be v2.30+

# build all services
docker compose build

# start the stack
docker compose up -d

# check logs
docker compose logs -f radio gateway web

# open the dashboard
# https://<pi-ip>   (Caddy handles TLS)
```

## Bill of materials

| Item | Qty | Notes |
|---|---|---|
| Raspberry Pi 5, 16 GB | 1 | NVMe 1 TB, active cooler, Docker |
| WaveShare SX1262 LoRaWAN/GNSS HAT (SKU X003WZ16UJ) | 2 | One on Pi 5, one on breadboard |
| Raspberry Pi Pico 2W | 2 | TX + sensor reader |
| Adafruit BME680 breakout | 1 | I2C on Pico |
| Breadboard + jumpers | 1 set | For Pico + HAT |
| USB-C cable (programmer) | 1 | For Pico flash |
| 5 V 3 A power supply | 1 | Pi 5 |

## Hardware wiring

### Pi 5 → SX1262 HAT (X003WZ16UJ)

The HAT fits onto the Pi 5 40-pin header. Confirm BT is disabled to free UART0:

```bash
# on Pi 5
sudoedit /boot/firmware/config.txt
# add:
dtparam=krnbt=off
```

Pin mapping (HAT → Pi):
- 3V3 (pin 1) → HAT 3V3
- GND (pin 6) → HAT GND
- UART TX (pin 8 / GPIO14) → HAT RX
- UART RX (pin 10 / GPIO15) → HAT TX

The HAT exposes an STM32WLE5 that listens for AT commands. Test with:

```bash
# serial console
picocom /dev/ttyAMA0 -b115200
# type AT, should see OK
```

### Breadboard topology (Pico + HAT + BME680)

**R1 resolved → Option B (default).** The breadboard SX1262 is the WaveShare SX1262 LoRaWAN/GNSS HAT (X003WZ16UJ, STM32WLE5) — same SKU as the Pi 5 HAT. The HAT sits on a 2×20 female header on the breadboard and is driven by **Pico TX** over UART using a minimal AT-command forwarder. No standalone SX1262 module required.

**Wiring between Pico TX and HAT (4 wires):**

| HAT pin | Pico pin | Purpose |
|---|---|---|
| 5V | VBUS | Power (HAT takes 5 V, has its own 3.3 V regulator) |
| GND | GND | Common ground |
| UART TX | GP1 | Pico reads AT responses |
| UART RX | GP0 | Pico sends AT commands |

Baud: confirm from the WaveShare AT spec (typical 9600 or 115200); set both sides to the same value.

**Pico TX firmware (`firmware/pico-tx/`) is an AT forwarder:**
- Receives `$ENV,T=...,H=...,P=...,G=...,IAQ=...` NMEA-style lines from Pico B over UART (921600 baud).
- Wraps each line in a WaveShare AT send command (e.g. `AT+SEND=0,<len>,<hex>`).
- Writes the command to the HAT over UART, awaits the HAT's TX-DONE response, loops.

The same SX1262 frame format (PRD §5) is used on both sides; the Pi 5 HAT (gateway side) is driven by `apps/radio/`, the breadboard HAT (sensor side) is driven by `firmware/pico-tx/`.

**Pico B** reads the BME680:

| BME680 | Pico 2W | Notes |
|---|---|---|
| VIN | 3V3_OUT | 3.3 V from Pico B |
| GND | GND | |
| SDA | GP4 | I2C0 SDA |
| SCL | GP5 | I2C0 SCL |

**Pico B → Pico A** (sensor to TX, one-way):

| Pico B (TX) | Pico A (RX) | Notes |
|---|---|---|
| GP0 (UART0 TX) | GP4 (UART1 RX) | NMEA-style `$ENV,...` lines at 921600 baud |
| GND | GND | Common ground |

The cross-over is GP0 → GP4, not GP0 → GP1, because GP0/GP1 on Pico A are reserved for the HAT UART (see the table above). See the full GPIO map in `.ai/decisions/lorawan-mesh/2026-12-03--gpio-map.md`.

Baud: 921600. Protocol: NMEA-style lines, e.g.:

```
$ENV,T=23.4,H=45.2,P=1013.25,G=12345,IAQ=65*XX\r\n
```

#### Alternative: Bare SX1262 module on breadboard (SPI direct, not the default)

If you later want to swap to a bare SX1262 915 MHz module (e.g. Waveshare "SX1262 LoRa Node Module", ~$10) and skip the AT layer, Pico TX becomes a direct SPI driver. Pin map for that path (kept for reference, not used in the default plan):

| Bare SX1262 | Pico 2W | Notes |
|---|---|---|
| 3V3 | VBUS | or 3V3 out |
| GND | GND | |
| SCK | GP10 | SPI0 SCK |
| MISO | GP12 | SPI0 RX |
| MOSI | GP11 | SPI0 TX |
| NSS | GP9 | Chip select (active low) |
| BUSY | GP15 | |
| DIO1 | GP14 | TX done interrupt |
| RST | GP13 | Reset (active low) |

This path is simpler firmware (~200 LOC) but requires a separate SPI bring-up. Not the default for this project.

### Power sequencing

1. Power Pi 5 first (wait for Linux boot).
2. Power the breadboard via the Pico's USB-C (or a 5 V supply to VBUS).
3. Both sides should enumerate.

### Flashing the firmware on the Pico 2W

Full runbook lives in [`docs/PRD.md §14`](docs/PRD.md#14-pico-firmware-flashing-phase-1-bring-up-procedure). Quick version:

```bash
# one-time: build the toolchain image
docker compose build pico-build

# build a firmware image
docker compose run --rm pico-build firmware/pico-sensor
docker compose run --rm pico-build firmware/pico-tx

# flash: hold BOOTSEL while plugging USB, then copy the UF2
cp firmware/pico-sensor/build/pico_sensor.uf2 /media/$USER/RPI-RP2/

# verify on the USB-CDC serial console
picocom /dev/ttyACM0 -b115200   # expect pico-sensor banner + $ENV lines
picocom /dev/ttyACM1 -b115200   # expect pico-tx banner + AT echo
```

### First TX/RX check

On the Pi 5:

```bash
# listen on UART
picocom /dev/ttyAMA0 -b115200

# send a test packet via AT (refer to WaveShare AT command spec)
# > AT+SEND=0,5,48656C6C6F
# should see TX DONE
```

On the Pico side, flash the firmware (see `firmware/`), and you should see incoming packets appear in Postgres via the radio service.

## Project structure

```
mesh-lora/
├── apps/
│   ├── web/                # TS + Vite + Tailwind SPA
│   ├── gateway/            # TS Node WebSocket fan-out
│   ├── radio/              # C++20 liburing SX1262 driver
│   ├── ml/                 # C++20 ML: eigen, PCA, T², TF Lite
│   ├── llm/                # Phase 3: llama.cpp + Qwen
│   └── telegram/           # Phase 3: polling bot
├── firmware/
│   ├── pico-tx/            # C++ Pico SDK, SX1262 TX
│   └── pico-sensor/        # C++ Pico SDK, BME680 → UART
├── infra/
│   ├── docker-compose.yml  # all services
│   ├── caddy/              # reverse proxy config
│   └── vault/              # secrets manager (initial setup)
├── contract/               # shared TypeScript types
├── docs/
│   └── PRD.md              # this document's deep dive
└── .ai/                    # memory (per AGENTS.md)
```

## Development workflow

All builds and tests run **inside Docker** per the `docker-testing` skill. Never install dependencies on the host.

```bash
# rebuild a single service
docker compose build radio

# restart one service
docker compose up -d --force-recreate radio

# logs for a specific service
docker compose logs -f radio

# enter a container for debugging
docker compose exec radio /bin/sh
```

## Phase roadmap

| Phase | Focus | Key deliverables |
|---|---|---|
| P1 | Hardware, radio, live UI | BME680 → Pico → LoRa → Pi 5 → Postgres → Web dashboard |
| P2 | ML pipeline + EDA | Eigen/PCA/T² → TF Lite → per-packet scoring, backtest UI, 3D PCA blob |
| P3 | Telegram + Qwen LLM | Bot polls Telegram → Qwen2.5-Coder-3B-Instruct (llama.cpp) → reply |

See [`docs/PRD.md`](docs/PRD.md) for full details.

## Security

- No secret ever in code, logs, or `.ai/` memory.
- All secrets flow through Vault (Docker network `secrets`).
- JWT auth on WebSocket; mTLS between services.
- See PRD §9 and the `security-rbac-zero-trust` skill.

## Current status (as of 2026-12-03 evening)

Phase 1 plan is approved. Plan docs (`docs/PRD.md`, this README) and the architecture decisions in `.ai/decisions/lorawan-mesh/` are the source of truth. Code is **partially scaffolded**:

| Area | State | Notes |
|---|---|---|
| Plan docs (`PRD.md`, `README.md`, decisions) | done | PRD §11 R1 resolved to Option 2; GPIO map recorded |
| Docker toolchain (`infra/`) | done | `pico-build` image; CMake pinned to 3.31.6 |
| `firmware/pico-sensor/` | skeleton | I2C initialized, UART0 TX pin reserved; no BME680 driver yet |
| `firmware/pico-tx/` | skeleton | both UARTs initialized; no AT forwarder loop yet |
| `firmware/` UF2 builds | green | both produce 61 440-byte UF2s |
| `apps/radio/`, `apps/gateway/`, `apps/web/`, `apps/ml/` | not started | C++20 services still ahead |
| Pi 5 HAT bring-up | pending hardware | needs physical Pi 5 + HAT |
| Breadboard HAT bring-up | pending hardware | needs both Picos + HAT + BME680 wired per the GPIO map |

### Open sub-questions

- **WaveShare AT command spec** — default baud, sync-word configurability (`0x4D` per PRD §5), exact send-command shape. Read before writing the AT forwarder.
- **STM32WLE5 mode** — confirm whether the on-board MCU defaults to LoRaWAN MAC mode and what AT command switches it to raw-LoRa register mode.
- **Pi 5 UART / BT conflict** — verify `dtparam=krnbt=off` actually frees UART0 cleanly on the user's Pi 5 image.

### Next steps for you (in rough order)

1. **Wire the Pi 5 HAT.** Confirm `AT` over UART responds (per `Hardware wiring` above).
2. **Wire the breadboard per the GPIO map** (`.ai/decisions/lorawan-mesh/2026-12-03--gpio-map.md`). Mount the second HAT on a 2×20 female header on the breadboard, jumper the 4 HAT wires + the Pico B ↔ Pico A cross-over + BME680.
3. **Flash `pico_sensor.uf2` to Pico B and `pico_tx.uf2` to Pico A** (BOOTSEL + drag-and-drop per PRD §14).
4. **Verify on the USB-CDC consoles** that both Picos print their version banner. This is the first end-to-end smoke before any driver work.
5. **Read the WaveShare AT spec** from the wiki. Unblocks the AT forwarder.
6. **Approve** the next code subtask (BME680 driver or AT forwarder) when ready.

Once the breadboard hardware enumerates and both banners are visible, the firmware work resumes — BME680 driver, `$ENV,...` line emitter, AT forwarder loop, then the Pi 5 side (`apps/radio/`, `apps/gateway/`, `apps/web/`) for the live dashboard.

## License

MIT.