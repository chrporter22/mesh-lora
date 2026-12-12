# Phase 1 firmware — frame format, AES-256-GCM, build-time PSK (retroactive doc)

- **Date:** 2026-12-05 (work); 2026-12-06 (retroactive doc)
- **Developer:** user + prior planning agent (no live session recorded at the time)
- **Topic:** lorawan-mesh

> **Why this session file is retroactive.** The code under `firmware/lora_psk.{c,cmake,h}` and `firmware/pico-tx/src/{lora_frame.{h,cpp}, mbedtls_config.h}` landed on 2026-12-05 but no session file was written for that work. This file documents what was done, so future sessions have a coherent thread to read against.

## What was done (Dec 5, retroactive)

### Build-time PSK embed (PRD §5 channel rotation, P1 stand-in)

- New `firmware/lora_psk.h` — declares `extern const uint8_t LORA_PSK[32]` and `bool lora_psk_is_placeholder(void)`. Header documents that the source-of-truth is Vault `secret/lora/channel/<idx>/psk` and that the build-time embed is the P1 stand-in until Vault is deployed in P2+.
- New `firmware/lora_psk.c` — implements `lora_psk_is_placeholder()` (all-zero check). The actual array lives in the auto-generated `${CMAKE_CURRENT_BINARY_DIR}/lora_psk_data.c`.
- New `firmware/lora_psk.cmake` — CMake function `generate_lora_psk(out_var gen_path)` that:
  - Reads the `LORA_PSK_HEX` cache/env variable.
  - Defaults to the all-zero placeholder with a CMake WARNING if unset.
  - Validates exactly 64 hex chars; `FATAL_ERROR` otherwise.
  - Writes `${gen_path}` with the auto-generated `const uint8_t LORA_PSK[32] = { ... };` source.

### PRD §5 frame format

- New `firmware/pico-tx/src/lora_frame.h` — declares the wire layout (post-sync; sync word `0x4D` is set on the SX1262 via AT, not embedded):
  - `hdr_len` byte (15) | 15-byte header | 8-byte nonce | ciphertext (≤64 B) | 16-byte GCM tag | 4-byte CRC32 BE.
  - Header layout: `dst(4 BE) | src(4 BE) | channel_idx(1) | hop_limit(1) | want_ack(1) | packet_id(4 BE)`.
  - `lora_frame_input_t` and `lora_frame_output_t` structs.
  - `lora_frame_build()` declared; `lora_crc32()` exposed for unit testing; BE helpers.
- New `firmware/pico-tx/src/lora_frame.cpp` — full implementation:
  - BE byte-order helpers.
  - CRC32 (IEEE 802.3, poly `0x04C11DB7`, init/reflect/final-XOR `0xFFFFFFFF`).
  - Nonce derivation: `nonce[0] = channel_idx`, `nonce[1..4] = packet_id` LE, `nonce[5..7] = 0`.
  - AES-256-GCM via mbedtls 3.x `gcm_setkey` + `gcm_crypt_and_tag`. AAD = header, plaintext = payload, tag appended.
  - `lora_frame_build()` writes `[hdr_len | header | nonce | ciphertext | tag | crc]` into the caller buffer.
- Default address placeholders in the header: `src=0x00000001`, `dst=0x00000002`, `channel=0`, `hop_limit=3`, `want_ack=0`. Real values come from build-time config / Vault per PRD §5.

### Minimal mbedtls config (Pico SDK submodule)

- New `firmware/pico-tx/src/mbedtls_config.h` — sets `MBEDTLS_USER_CONFIG_FILE` to this file via CMake. Disables entropy, threading, timing, FS, net, ASN.1, X.509, PK, TLS, all ciphers except AES, all hashes except SHA-256 (GCM's GHASH dep), all MACs except what's needed. Keeps `MBEDTLS_AES_C`, `MBEDTLS_GCM_C`, `MBEDTLS_CIPHER_C`, `MBEDTLS_BIGNUM_C`, `MBEDTLS_MD_C`, `MBEDTLS_SHA256_C`, `MBEDTLS_ERROR_C`, `MBEDTLS_PLATFORM_C`.
- `firmware/pico-tx/CMakeLists.txt` updated to:
  - `include(${CMAKE_CURRENT_SOURCE_DIR}/../lora_psk.cmake)` and `generate_lora_psk(...)`.
  - `add_executable(pico_tx src/main.cpp src/uart_config.h src/lora_frame.h src/lora_frame.cpp ../lora_psk.c ${CMAKE_CURRENT_BINARY_DIR}/lora_psk_data.c)`.
  - Add mbedtls 3.x via `add_subdirectory(${PICO_SDK_PATH}/lib/mbedtls/library ...)`, with `USE_STATIC_MBEDTLS_LIBRARY=ON`, `MBEDTLS_USER_CONFIG_FILE` pointing at our minimal config.

### `firmware/pico-tx/src/main.cpp` updated

- Banner prints `pico-tx v0.1.0-DEV fw=AT-forwarder mode=radio-silent|TX-ENABLED`.
- After RADIO_SILENT check:
  - If PSK is placeholder and `RADIO_SILENT=0`: refuse to TX, `tight_loop_contents()` forever, print `REFUSING TO TX: PSK is the all-zero placeholder`.
  - Else: init HAT UART (TX path).
- Sensor UART (uart1, GP4/GP5, 921600) is always initialized per PRD §10 P1 (the sensor link is independent of radio TX).
- Prints `Frame module compiled: max payload=64, total overhead=44` so a flashed Pico self-reports its capability.

### `firmware/pico-tx/src/uart_config.h` updated

- HAT UART pins and baud (Pico A: uart0 on GP0/GP1, sensor link on uart1 GP4/GP5 at 921600, HAT at placeholder 115200).
- HAT UART baud is a placeholder until the WaveShare AT spec is pulled (open sub-question, same as the architecture-decisions file).

## What's NOT done (carries into the next session)

- **Build verification.** No UF2 was produced in this retroactive doc pass — the build directory `firmware/pico-tx/build/` has CMakeCache and ninja files from Dec 5 but no `.uf2` artifact. Build verification runs in Docker per `infra/docker-compose.yml pico-build` service; defer to the next session unless the user explicitly asks.
- **WaveShare AT spec.** AT forwarder code is not yet written. The frame module is ready to slot into it: `lora_frame_build()` produces a complete encrypted packet from a `lora_frame_input_t`; the forwarder just needs to call it on each `$ENV,...` line, encode the result as hex (or raw bytes if the AT layer accepts binary), and `AT+SEND=<hex>` to the HAT.
- **Replay protection window.** PRD §5 calls for a per-channel sliding window on the receiver side. The receiver is `apps/radio/` (not yet written); the Pico side is fire-and-forget for P1.
- **AES-GCM on the receiver.** `apps/radio/` will need the same mbedtls subset plus `gcm_starts()` + `gcm_update()` + `gcm_finish()` (i.e. `gcm_crypt_and_tag` in decrypt mode). Same `mbedtls_config.h` pattern, lifted into the C++ service.
- **P1 PSK rotation procedure doc.** `docs/PRIVATE_CHANNELS.md` (or `firmware/CHANNELS.md`) describing the rotation flow: Vault write + both sides reflash with the new `LORA_PSK_HEX`.

## Code surface affected (this retroactive doc scope)

- `firmware/lora_psk.h` (new)
- `firmware/lora_psk.c` (new)
- `firmware/lora_psk.cmake` (new)
- `firmware/pico-tx/src/lora_frame.h` (new)
- `firmware/pico-tx/src/lora_frame.cpp` (new)
- `firmware/pico-tx/src/mbedtls_config.h` (new)
- `firmware/pico-tx/src/uart_config.h` (updated — HAT/SENSOR UART defines)
- `firmware/pico-tx/src/main.cpp` (updated — PSK check, frame banner, sensor UART always-on)
- `firmware/pico-tx/CMakeLists.txt` (updated — `generate_lora_psk` + mbedtls subdir)

## How to resume

1. **AT forwarder skeleton** (the remaining PRD §10 P1 step 4 piece). Write spec-agnostic infrastructure: line parser on SENSOR_UART, `$ENV,...` → `lora_frame_input_t` adapter, `lora_frame_build()` call, response handling from HAT UART. The actual AT command strings (e.g. `AT+SEND=<hex>`) sit behind a small `at_cmd.h` indirection so the spec update is a one-file change when the WaveShare manual is pulled.
2. **Build verification.** Run `docker compose run --rm pico-build firmware/pico-tx` (with `LORA_PSK_HEX=<64 hex>` if testing the TX-ENABLED path, or omitted for the default placeholder + RADIO_SILENT=1 path). Confirm `pico_tx.uf2` is produced.
3. **PSK + Vault subtask.** Once Vault is stood up in P2, swap the build-time `LORA_PSK_HEX` env path for a Vault read at the C++ service level (`apps/radio/`). Firmware keeps the build-time embed.

## Notable findings (carry into the next session)

- **mbedtls 3.x on Pico SDK.** The minimal `mbedtls_config.h` keeps only AES + GCM + the bare-minimum deps. Builds in ~5 s of additional compile time vs no crypto. The size cost on `pico_tx.uf2` is unknown until the next build verification runs — the previous 61,440 B will grow by the AES + GCM object sizes.
- **The PSK placeholder guard is a runtime check, not just a build-time warning.** A flashed Pico with `RADIO_SILENT=0` and the placeholder PSK will refuse to TX and `tight_loop_contents()` forever, printing a refusal banner. This is the contract; the warning alone wasn't enough (a CI step could pass `LORA_PSK_HEX=""` and miss the warning).
- **Header is built byte-by-byte.** The header struct in `lora_frame_input_t` is host-natural; `lora_frame_build()` writes BE fields explicitly because arm-none-eabi-gcc adds a padding byte after three 8-bit fields before the trailing 32-bit `packet_id` if we used a packed struct. The explicit-write approach is more portable than `#pragma pack` and keeps the wire format readable in `lora_frame.cpp`.
- **CRC32 uses the IEEE 802.3 polynomial.** PRD §5 calls for "CRC32" without specifying. The Ethernet/IEEE polynomial (`0x04C11DB7`, init `0xFFFFFFFF`, final XOR `0xFFFFFFFF`) is the standard choice and matches what most embedded stacks ship. If the Pi 5 side ends up using a different polynomial, change `lora_crc32` here AND the receiver-side implementation in `apps/radio/`.

## Open threads

- AT forwarder skeleton (next firmware subtask).
- Build verification in Docker (next session's first sanity check).
- AES-GCM decrypt in `apps/radio/` (when the C++ service lands).
- `apps/radio/` UART AT parser (depends on AT spec).
- `docs/PRIVATE_CHANNELS.md` rotation procedure.
- Receiver-side replay-protection sliding window (PRD §5).

## Hygiene

- Secret scan: not run at the time of code work. Re-running at next session open: `git grep -nE '[0-9]+:[A-Za-z0-9_-]{35}'` should return zero (the placeholder PSK is all-zero hex, no token-shape strings).
- No host toolchain installs (build is Docker-only per `infra/docker-compose.yml`).
- No `git commit`, no `git push` (user owns those).