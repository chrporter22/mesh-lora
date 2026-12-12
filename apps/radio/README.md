# apps/radio

C++20 + liburing service. Opens UART to the Pi-side WaveShare SX1262 LoRaWAN/GNSS HAT (X003WZ16UJ), parses AT-event frames, persists each packet to Postgres, and emits a JSON envelope to a local Unix socket for `apps/gateway` to consume.

Status: **scaffold** — directory and CMakeLists in place, `main.cpp` is a stub. Implementation lands in P1.

## Responsibilities (PRD §4)

- Drives the SX1262 over UART AT commands (`AT+SEND`, `AT+RECV`, `AT+MODE=LORA`, `AT+SYNCWORD=4D`, etc.).
- Decrypts incoming frames using AES-256-GCM with the per-subchannel PSK pulled from Vault at startup.
- Verifies PRD §5 frame layout (sync / hdr_len / header / nonce / payload / tag / crc).
- Writes each received packet to the `packets` table in Postgres.
- Emits a JSON envelope to the local Unix socket `/run/mesh-lora/radio.sock` (or similar).

## Build

Run from the repo root:

```bash
docker compose run --rm cpp-build apps/radio
```

(The `cpp-build` service lands alongside `pico-build` in `infra/docker-compose.yml` in P1.)

## Dependencies

- liburing (async I/O)
- libpqxx (Postgres)
- `libs/cpp_log/` (NDJSON structured logger)
- `libs/cpp_http/` (HTTP/1.1 parser for the control-plane endpoints)
- `contract/` (Envelope union, PacketView, etc.)
- mbedtls (AES-256-GCM, matching the firmware's `mbedtls_config.h` shape)
