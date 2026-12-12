# Phase 1, subtask 3 — stub-TX flag + BME680 driver

- **Date:** 2026-12-04
- **Developer:** user + planning agent
- **Topic:** lorawan-mesh

## Request

User resumed after the 2026-12-03 leave-off handoff. Two requests in this session:

1. **"continue with build plan, don't transmit RX/TX radio in testing"** — Phase 1 firmware work was next. The user explicitly said: write the code as if production, but gate every path that can energize the SX1262 radio behind a runtime/build flag. Build default is silent; production builds override with `-DRADIO_SILENT=0`.

2. **"I need to create my private channel to transmit"** — clarified to mean the PRD §5 default design (sync word `0x4D` + 8 Vault-stored PSKs, P1 uses channel 0). Confirmed as the right choice; no deviation from PRD needed. **PSK/Vault subtask deferred** until BME680 is verified on the bench.

## What was done

### Stub-TX flag (subtask 1)

- New `firmware/radio_silent.h` — single source of truth, default `#define RADIO_SILENT 1`. Comment names the guarded sites so future contributors don't bypass it.
- `firmware/pico-tx/src/main.cpp` — `#if RADIO_SILENT` skips HAT UART init; banner prints `mode=radio-silent` so a flashed Pico can't pretend it's TX-capable. Pins stay `GPIO_FUNC_NULL`.
- `firmware/pico-tx/CMakeLists.txt` and `firmware/pico-sensor/CMakeLists.txt` — `target_include_directories(... PRIVATE src ..)` so both trees find the parent `firmware/radio_silent.h` regardless of where the build is invoked from.

### BME680 driver (subtask 2)

- `firmware/pico-sensor/src/bme680.h` — `bme680_t` handle struct, `bme680_sample_t` output struct, `bme680_init`/`bme680_read`. Calibration fields are explicit (par_t1..t3, par_p1..p10, par_h1..h7, par_g1..g11) so the Bosch formulas map 1:1.
- `firmware/pico-sensor/src/bme680.cpp` — Bosch datasheet §4.2.2/§4.2.3 implementation. Forced-mode single-shot reads, ×1 oversampling for T/P/H, IIR filter off, gas heater **disabled** (IAQ lives in apps/ml, not on-Pico — per user decision in this session). Calibration read uses direct per-register access because the params are non-contiguous in the register map (par_t1 at 0xE9+0x8A, par_g* across 0x50..0x63, etc.).
- Address probe: tries `0x77` then `0x76` (PRD §11 R2).

### `$ENV,...` emitter (subtask 3)

- `firmware/pico-sensor/src/main.cpp` — initializes UART0 at 921600 baud on GP0, prints banner, runs a 1 Hz read loop:
  ```
  $ENV,seq=N,t=21.34,h=44.10,p=1013.2,g=-1.00,t_chip=21.34\r\n
  ```
  Gas is `-1.0` (heater disabled). LED on GP25 toggles on each successful TX for visual sanity.
- Failure handling: any read failure logs to USB-CDC and skips the line; sequence number still increments so the receiver can detect gaps.

### Validation (subtask 4)

- Both firmwares build clean in Docker:
  - `firmware/pico-sensor/build/pico_sensor.uf2` — 69,120 B (was 61,440)
  - `firmware/pico-tx/build/pico_tx.uf2` — 61,440 B (unchanged — silent path skips HAT init)
- Banners confirmed via `strings` on the UF2s.
- No `std::cout` in firmware (the AGENTS.md ban is for `apps/` C++ services; firmware uses Pico SDK `printf` over USB-CDC, which is the standard Pico pattern and matches PRD §14).
- Secret scan clean.

## What's NOT done (carries into the next session)

- **Bench validation.** The BME680 driver is unit-testable only against the live chip. The user has not yet wired the breadboard; flashing requires the next hardware-bring-up step (PRD §14, leave-off handoff step 2).
- **AT forwarder.** Skipped per user direction (BME680 first).
- **PSK / Vault subtask.** Deferred. When the user wants it:
  1. Generate 32 random bytes for channel 0 PSK.
  2. Store in Vault under `secret/lora/channel/0/psk` (KV v2). Per PRD §5 — channel 0 placeholder must be rotated before first TX.
  3. Add a CMake `-DLORA_PSK_HEX=...` flag to `firmware/pico-tx` (and a symmetric flag for the radio side). Embed at build time as a `uint8_t[32]` array.
  4. Document rotation procedure: when a channel is rotated, both sides reflash with the new PSK (no OTA).
- **Encryption on the wire.** PRD §5 AES-256-GCM. Until the WaveShare AT spec is pulled and the AT forwarder lands, this can't be tested end-to-end.
- **Production HAT path.** `firmware/pico-tx/src/main.cpp` still has the HAT init branch under `#if !RADIO_SILENT` — that's the contract. Once AT forwarder code lands, it goes inside that branch too.
- **`firmware/pico-tx/` has no banner for `firmware` directory but is a sibling** — both trees now read `../../radio_silent.h`. If a third firmware tree is added, no changes needed; if it moves, adjust the `..` in CMake.

## Code surface affected

- `firmware/radio_silent.h` (new) — RADIO_SILENT default-on guard.
- `firmware/pico-sensor/CMakeLists.txt` — adds `bme680.{h,cpp}` to target, adds `..` to include path.
- `firmware/pico-sensor/src/main.cpp` — RADIO_SILENT banner, BME680 init/read loop, UART0 init at 921600, LED toggle, halt-on-init-failure blink.
- `firmware/pico-sensor/src/bme680.h` (new) — public API + calibration structs.
- `firmware/pico-sensor/src/bme680.cpp` (new) — Bosch register map + compensation.
- `firmware/pico-tx/CMakeLists.txt` — adds `..` to include path.
- `firmware/pico-tx/src/main.cpp` — RADIO_SILENT banner + `#if RADIO_SILENT` guard around HAT UART init.

## How to resume

1. **Bench-validate BME680.** User wires breadboard per `.ai/decisions/lorawan-mesh/2026-12-03--gpio-map.md`, flashes `pico_sensor.uf2`, opens `picocom /dev/ttyACM0 -b115200`. Expect:
   - Banner: `pico-sensor v0.1.0-DEV fw=BME680-i2c mode=radio-silent`
   - `$ENV,seq=0,...` lines at 1 Hz on UART0 GP0 (need a separate USB-UART bridge on Pico B GP0 to observe, or sniff with a logic analyzer)
   - `BME680 ready at 0x77` (or `0x76` if SDO is strapped low)
2. **After validation: PSK + Vault subtask.** Generate, store, embed, document.
3. **After PSK: pull WaveShare AT spec.** Unblocks the AT forwarder.
4. **After AT spec: write AT forwarder inside `#if !RADIO_SILENT`.** Frame format + AES-256-GCM as separate functions so they're testable in isolation.

## Decisions logged this session

- **Decision (private channel):** PRD §5 default — sync word `0x4D`, 8 Vault-stored PSKs, P1 uses channel 0. See `.ai/decisions/lorawan-mesh/2026-12-04--private-channel-design.md`.
- **Decision (stub-TX flag):** `RADIO_SILENT=1` is the build default; production uses `-DRADIO_SILENT=0`. All HAT/AT paths gated from day 1. See `.ai/decisions/lorawan-mesh/2026-12-04--radio-silent-flag.md`.

## Notable findings (carry into the next session)

- **`(uint8_t[]){...}` compound literals are C99, not C++.** The first build of `bme680.cpp` failed with "taking address of temporary array". Fixed by using named local arrays + helper functions `write_reg` / `read_regs`. Worth flagging in the firmware coding standard — Pico SDK examples use C-style compound literals but our trees compile as C++.
- **BME680 calibration is non-contiguous.** par_t1 spans 0xE9 and 0x8A; par_g1..par_g11 span 0x50..0x63 with reserved holes. A simple `0x89..0x9F` block read doesn't work — must read each register pair explicitly. Documented inline in `bme680.cpp`.
- **Bosch IAQ is not on-Pico.** Per user decision this session, gas-resistance is emitted raw and IAQ computation lives in `apps/ml/` (P2). The gas heater is disabled in `bme680_init` (`run_gas = 0`), so gas-resistance ADC reads return `0x3FF` (invalid marker) — we emit `-1.0` for `g` in the `$ENV` line.
- **`firmware/radio_silent.h` lives at the firmware root** so both trees include it via `..`. Keeps the policy in one place; CMakeLists carries a single `target_include_directories(... ..)` line each.

## Open threads

- Bench validation of BME680 (user task — hardware bring-up).
- PSK/Vault subtask (deferred by user).
- AT forwarder (depends on WaveShare AT spec, not yet pulled).
- AES-256-GCM encryption layer (depends on AT forwarder + PSK).
- Frame format implementation (PRD §5 — sync(2), hdr_len, header, nonce(8), payload, tag(16), crc32).
- Four C++ services, contract/, prod docker stack, CI — unchanged from prior session.

## Hygiene

- Secret scan: clean (only matches the .gitignore comment line).
- No host toolchain installs.
- No `git commit`, no `git push` (user owns those).
