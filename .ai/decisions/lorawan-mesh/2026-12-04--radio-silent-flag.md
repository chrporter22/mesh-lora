# Decision — radio-silent build flag (RADIO_SILENT)

- **Date:** 2026-12-04
- **Decided by:** user (request: "don't transmit RX/TX radio in testing")
- **Topic:** lorawan-mesh

## Decision: gate every code path that can energize the SX1262 radio behind `RADIO_SILENT`, default ON

The Phase 1 firmware bring-up runs in a sandbox where the user wants zero risk of energizing the radio. A flashed Pico must never key the SX1262 by accident — even if the user forgets to disconnect the HAT, even if the AT forwarder is buggy, even if the wrong firmware is loaded onto the wrong Pico. The build default must be safe.

### Mechanism

- Single header `firmware/radio_silent.h`:
  ```c
  #ifndef RADIO_SILENT
  #define RADIO_SILENT 1
  #endif
  ```
- Every firmware tree (`firmware/pico-tx/`, `firmware/pico-sensor/`, future trees) includes this header and guards every radio-touching path:
  - `firmware/pico-tx/src/main.cpp`: HAT UART init (already done).
  - Future `AT+SEND=...` callsites in the AT forwarder.
  - Any future code that touches `gpio_set_function` on a HAT pin.
- Production builds override with `-DRADIO_SILENT=0` (passed via CMake). Default stays ON.

### Contract

A flashed, default-built Pico prints `mode=radio-silent` in its banner. A flashed Pico without that string is a production build and must never be deployed to a bench where the HAT is powered unless the user has explicitly opted into TX.

### Why

- **Defense in depth.** Layer 1: the user can simply not power the HAT. Layer 2: this flag makes it impossible for a default-build firmware to even talk to the STM32WLE5.
- **Bench safety.** The HAT, when powered, will key on any `AT+SEND`. Even a test-runner can't accidentally energize the air.
- **Repeatable CI.** If/when CI flashes a Pico for hardware-in-loop testing, it can build with `-DRADIO_SILENT=1` and skip the entire radio path.
- **Future-proof.** New radio code paths get guarded from day 1; there's no point in the lifecycle of this firmware tree where TX is the default.

### Verification

- `firmware/pico-sensor/build/pico_sensor.uf2` (default build, RADIO_SILENT=1): 69,120 B, banner includes `mode=radio-silent`.
- `firmware/pico-tx/build/pico_tx.uf2` (default build, RADIO_SILENT=1): 61,440 B, banner includes `mode=radio-silent`, prints `Do not power the HAT in this build.`
- `strings` on both UF2s confirms banner text is present.
- Override path (`-DRADIO_SILENT=0`) not yet exercised in builds — deferred until the AT forwarder lands and the HAT is wired.

### Related decisions

- PRD §10 Phase 1 hardware bring-up — flag is part of the bench-safe bring-up path.
- PRD §5 — sync word `0x4D` and AES-256-GCM are the on-air obfuscation layer; this flag is the *development*-time obfuscation layer. They don't overlap.

### Open follow-up

- When the AT forwarder is written, every `AT+SEND=...` site must use `#ifndef RADIO_SILENT` / `#endif` around the actual send. The forwarder code itself (the parsing, the framing) can stay outside the guard so it's exercised in silent mode and tests can assert on it.
- When production builds are cut, the build pipeline must pass `-DRADIO_SILENT=0` AND set the Vault-stored channel-0 PSK to a non-placeholder value (PRD §5 channel-0 placeholder rotation).
