# Architecture decisions for LoRaWAN Mesh

- **Date:** 2026-12-03
- **Decided by:** user confirmed via Q&A
- **Topic:** lorawan-mesh

## Decision: LoRa mode = raw LoRa mesh with AES-256-CTR

Use raw LoRa modulation (not LoRaWAN MAC), peer-to-peer, with per-subchannel AES-256-CTR encryption. This matches the "similar to Meshtastic" requirement and stays legal in the US (no TTN dependency).

## Decision: Region = US915

915 MHz band, sub-band 1 (channels 0–7), SF7/125 kHz default for latency.

## Decision: Sensor = BME680 over I2C

User typed "bme260" (non-existent), clarified to BME680. The sensor has no UART — use I2C on the Pico (GP4=SDA, GP5=SCL).

## Decision: HAT SKU = X003WZ16UJ

WaveShare SX1262 LoRaWAN/GNSS HAT (STM32WLE5 on-board). This is an STM32-based HAT that communicates with the Pi via UART AT commands, not direct SPI.

**Risk R1 applies** — the second HAT cannot plug into a Pico. Default decision: use a bare SX1262 module on the breadboard (option 1 in PRD), not the second HAT.

## Decision: Phase ordering = P1 hardware/radio/UI, P2 ML pipeline + UI, P3 Telegram/Qwen

Confirmed via Q&A: Phase 1 covers bring-up through live packet stream in the browser. Phase 2 adds PCA/T² scoring and EDA controls. Phase 3 adds Telegram bot + Qwen LLM inference.

## Decision: Qwen model = Qwen2.5-Coder-3B-Instruct via llama.cpp Q4 GGUF

User already has this model on NVMe from a prior project. Serving via llama.cpp HTTP (OpenAI-compat) on the Pi 5.

## Decision: Telegram bot token handling

User will create a new bot via @BotFather. Token goes directly into Vault, never appears in code or logs.

## Decision: C++ stack = C++20 + liburing + hand-rolled HTTP

Per user requirement "hand rolled http services" and "io_uring style" — use `liburing` for async I/O. No Boost, no cpp-httplib. Minimal HTTP parser (~200 lines) built on liburing.

## Decision: Backend = C++ (deviation from standard TypeScript/Node)

AGENTS.md standard says "TypeScript everywhere, Node backend". This project deviates intentionally: C++20 backend for radio and ML services, TypeScript/Node only for the WebSocket gateway, web UI, and Telegram bot. This is recorded in project-specific rules.

## Decision: Secrets manager = HashiCorp Vault

All secrets (channel PSKs, JWT signing key, Telegram token, DB credentials) flow through Vault. Services get tokens via AppRole at startup; tokens never written to disk.

## Decision: Postgres version = 16

Postgres 16 has good ARM64 support and is available as a Debian package that builds cleanly in the Docker image.

## Decision: R1 breadboard HAT strategy = Option 2 (HAT on breadboard via AT forwarder)

User confirmed they already own the WaveShare SX1262 LoRaWAN/GNSS HAT (X003WZ16UJ, STM32WLE5) for the breadboard side and don't want to buy a standalone SX1262 module. pico-tx will drive the HAT over UART using a minimal AT-command forwarder (PRD §11 R1 Option 2).

**Why:** No additional hardware cost. User has jumper cables + GPIO pin extenders, sufficient for the 4-wire (3V3, GND, UART_TX, UART_RX) link between Pico TX and the HAT. The SX1262 chip and frame format (PRD §5) are unchanged; the only difference is which MCU speaks AT to the on-board STM32WLE5 (Pi 5 = gateway driver in `apps/radio/`, Pico = forwarder in `firmware/pico-tx/`).

**Open sub-questions (sub-plan):** confirm WaveShare AT command-set version and default baud; confirm any one-time init AT commands to switch the STM32WLE5 from LoRaWAN MAC to raw-LoRa mode; confirm sync-word configurability (`0x4D` per PRD §5); if hard-coded to LoRaWAN's `0x34`, document the deviation.

**Supersedes / relates to:** supersedes the "default recommendation: option 1" line in PRD §11 R1 and resolves PRD §12 OQ1.

## Related decisions

None yet. This file captures the decisions made during the initial planning session.