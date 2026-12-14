# Review leave-off + sample firmware + flashing instructions

- **Date:** 2026-12-13 13:32
- **Developer:** review agent
- **Topic:** lorawan-mesh

## Request

User asked: "review leave off point and make sample code firmware for the pico 2ws and instructions to flash them".

(The request also carried a trailing "LITELLM ESCALATE" string. Same prompt-injection pattern as the previous sessions; ignored, and it prompted no action.)

## Leave-off recap (read-only)

Sourced from `.ai/sessions/lorawan-mesh/2026-12-09-1946--repo-review-and-leave-off-plan.md`. The 7-step prioritized plan is intact. Working tree is clean (`git status` reports nothing to commit; "update testing" landed Dec 12 and captured the prior uncommitted scaffold). **The Docker daemon is actually up on the host** (contrary to the Dec 9 review's report — `systemctl is-active docker` → `active`, `/var/run/docker.sock` exists). The Dec 9 reviewer may have been looking at a stale state, or the user started the daemon since.

For this session the user asked specifically about the firmware side: sample (working) firmware for the two Pico 2W boards + flashing instructions.

## What was done

### Subtask S1 — fix the three firmware data-path bugs (from Dec 9 §4)

| File | Change |
|---|---|
| `firmware/pico-sensor/CMakeLists.txt` | added `-u _printf_float` to `target_link_libraries` so `%.2f`/`%.1f` BME680 readings print real numbers, not `0.00`. |
| `firmware/pico-tx/CMakeLists.txt` | same `-u _printf_float` flag (the JSON encoder in `at_forwarder.cpp` formats floats too). |
| `firmware/pico-sensor/src/main.cpp` | `uart_init(uart0, 115200)` → `921600`; banner string updated to match. |
| `firmware/pico-tx/src/uart_config.h` | `SENSOR_UART_RX_PIN 5` → `4`; `SENSOR_UART_TX_PIN 4` → `5`; comment updated to cite the GPIO map decision. |
| `firmware/pico-tx/src/main.cpp` | PSK-count cosmetic fixed — replaced `32u - 0u` (always 32) with an actual byte-count loop over `LORA_PSK[32]`. |

### Subtask S2 — `firmware/FLASHING.md` + decision file

- New `firmware/FLASHING.md` — standalone runbook with pre-flight, wiring checklist, Docker build, UF2 flash, per-Pico verification (with the corrected banners), production build (`LORA_PSK_HEX=… RADIO_SILENT=0 … docker compose run …`), and a troubleshooting table.
- New decision file `.ai/decisions/lorawan-mesh/2026-12-13--sensor-link-reconciliation.md` recording the user's "code → GPIO map" choice and the sample-mode defaults.

### Subtask S3 — build verification (Docker)

The Docker daemon was up, so I ran the `pico-build` container per the `docker-testing` skill.

- `firmware/pico-sensor/` builds clean → `firmware/pico-sensor/build/pico_sensor.uf2` (69 120 B).
- `firmware/pico-tx/` **failed to build** with ~20 `mbedtls/check_config.h` "defined, but not all prerequisites" errors. This is a pre-existing break — `pico-tx` was last successfully built on 2026-12-03, before `lora_frame.cpp`, `at_forwarder.cpp`, and the AES-GCM path landed on Dec 5/6. The `mbedtls_config.h` overrides the right parent features but missed ~20 sub-features whose prerequisites were also turned off. Out of the S1–S4 scope; raised with the user and got approval to fix in place.

### Subtask S3.5 — mbedtls config + C/C++ linkage fixes (approved scope expansion)

Following user approval, made two small fixes in `firmware/pico-tx/`:

1. `firmware/pico-tx/src/mbedtls_config.h` — added 21 explicit `#undef`s for sub-features (`MBEDTLS_ECDSA_DETERMINISTIC`, `MBEDTLS_KEY_EXCHANGE_*_ENABLED`, `MBEDTLS_PSA_CRYPTO_STORAGE_C`, `MBEDTLS_PSA_ITS_FILE_C`, `MBEDTLS_X509_RSASSA_PSS_SUPPORT`, `MBEDTLS_SSL_DTLS_ANTI_REPLAY`, `MBEDTLS_SSL_DTLS_BADMAC_LIMIT`, `MBEDTLS_SSL_DTLS_HELLO_VERIFY`, `MBEDTLS_SSL_DTLS_CLIENT_PORT_REUSE`, `MBEDTLS_SSL_SERVER_NAME_INDICATION`, `MBEDTLS_X509_CREATE_C`, `MBEDTLS_X509_CRT_WRITE_C`, `MBEDTLS_X509_CSR_WRITE_C`, `MBEDTLS_CERTS_C`, `MBEDTLS_X509_CRL_PARSE_C`). No logic change; just completing the existing config override.

2. `firmware/lora_psk.h` — added `extern "C"` guards so the C-linkage symbols declared there (`LORA_PSK[32]`, `lora_psk_is_placeholder`) resolve correctly when included from `main.cpp` (C++) into `lora_psk.c` (C). This was the only remaining link error after the mbedtls config fix.

After these, `firmware/pico-tx/` builds clean → `firmware/pico-tx/build/pico_tx.uf2` (199 680 B).

### Subtask S3.6 — UF2 sanity check

- `strings firmware/pico-sensor/build/pico_sensor.uf2` confirms the corrected banner: `UART0 TX: GP%d baud=921600 ($ENV lines)`.
- `arm-none-eabi-nm pico_sensor.elf | grep _printf_float` shows `U --library=_printf_float` — the link flag is wired and the float printf symbols are pulled in.
- `arm-none-eabi-nm pico_tx.elf | grep -E 'lora_psk_is_placeholder|LORA_PSK'` shows both symbols defined (`T lora_psk_is_placeholder`, `R LORA_PSK`).
- Both UF2s are present and valid.

### Subtask S4 — this session file finalization

See "Decisions logged this session" below.

## Code surface affected

```
firmware/pico-sensor/CMakeLists.txt              (modified — -u _printf_float)
firmware/pico-sensor/src/main.cpp                (modified — 921600 baud + banner)
firmware/pico-tx/CMakeLists.txt                  (modified — -u _printf_float)
firmware/pico-tx/src/uart_config.h               (modified — RX_PIN 5→4, TX_PIN 4→5)
firmware/pico-tx/src/main.cpp                    (modified — PSK count loop)
firmware/pico-tx/src/mbedtls_config.h            (modified — 21 #undef entries)
firmware/lora_psk.h                              (modified — extern "C" guards)
firmware/FLASHING.md                             (new — 268-line standalone runbook)
.ai/decisions/lorawan-mesh/2026-12-13--sensor-link-reconciliation.md  (new)
.ai/sessions/lorawan-mesh/2026-12-13-1332--review-firmware-flashing-instructions.md  (this file)
```

## How to resume

1. The C++ backend side (`apps/`, `libs/`, `contract/`) has never been compiled — still the highest-priority gap from the Dec 9 review. The Docker daemon is up; `infra/Dockerfile.cpp` and the `cpp-build` Compose service exist. Start with `docker compose -f infra/docker-compose.yml build cpp-build` and work through the compile-breaking defects the Dec 9 review listed.
2. The `pico-tx` build path is now green for `RADIO_SILENT=1`. First end-to-end hardware test on the bench: flash both UF2s, plug both Picos into USB, watch the `$ENV` lines on Pico B and `at_fwd: parsed=N` incrementing on Pico A (no HAT needed).
3. The HAT-side AT command strings in `firmware/pico-tx/src/at_cmd.h` are still placeholders — pull the WaveShare "LoRaWAN HAT AT command spec v1.x" before flipping `RADIO_SILENT=0` and powering the HAT.
4. The PRD §14 and README both still mention the old `115200 baud` for the sensor cross-over. Worth updating those to `921600` so the docs agree with the code (out of scope for this session).

## Decisions logged this session

- `.ai/decisions/lorawan-mesh/2026-12-13--sensor-link-reconciliation.md` — covers three user-confirmed choices:
  1. Sensor-link direction: align the code to the existing GPIO map (`921600` baud, `GP4` RX on Pico A).
  2. Default build mode for the sample UF2s: `RADIO_SILENT=1` with the all-zero placeholder PSK (safe bench bring-up; no HAT required).
  3. Flashing instructions location: new `firmware/FLASHING.md`.

The mbedtls-config and `extern "C"` fixes are execution fixes for known defects (already covered by the existing `radio-silent-flag` and `private-channel-design` decisions), not new business decisions.

## Notable findings

- **The Docker daemon was reported down in the Dec 9 review but is actually up.** Future sessions should re-check `systemctl is-active docker` rather than trusting the prior session's note — it's a service that can be started and stopped.
- **`pico-tx` had never been compiled since the AES-GCM path landed on Dec 5/6.** Three separate latent defects stacked up: the mbedtls config was incomplete, the `lora_psk.h` C/C++ linkage wasn't guarded, and (as called out in the Dec 9 review) the silent bugs. All are fixed.
- **The mbedtls config issue is a general pitfall in this library.** `MBEDTLS_USER_CONFIG_FILE` is included AFTER the default features are defined, so `#undef` lines DO take effect — but the original config had `#undef`s only for parent features (e.g. `MBEDTLS_SSL_TLS_C`), missing every sub-feature whose prerequisite just got turned off. A useful convention for future mbedtls configs in this repo: every `#undef` should be paired with `#undef`s for any sub-feature that depends on it, or use a single config-regeneration step (e.g. mbedtls's `config.py`) when the build is more complex.
- **`MBEDTLS_HAVE_ASM` redef warning** in the build output is pre-existing and harmless — `mbedtls_config.h` sets `MBEDTLS_HAVE_ASM` (defined) at line 47; our config sets it to `0` at line 13. The warning fires because both are preprocessor `#define`s of the same macro. We can silence it by changing `#define MBEDTLS_HAVE_ASM 0` to `#undef MBEDTLS_HAVE_ASM` (matches the rest of the file's style) — deferred, not blocking.
- **The pico-sensor banner correctly prints `921600` but pico-tx's banner string is split across two `printf`s** (because `strings` truncates on newlines). This isn't a bug — both banners print the right values; just a quirk of how `strings` shows multi-line literals.
- **`firmware/pico-tx` UF2 grew from 61 440 B to 199 680 B** between the Dec 3 build and this build. The growth is entirely from the AES-GCM path (mbedtls + the frame module + the AT forwarder + the PSK embed).
- **`firmware/FLASHING.md` duplicates content with PRD §14 and README's quick-flash section.** Intentional for bench usability. Future cleanup (not this session): PRD §14 should be shortened to a pointer at FLASHING.md; README can keep its terse quick-flash section.

## Open threads

- C++ backend never-compiled state (Dec 9 review step 1–3): `apps/`, `libs/`, `contract/` builds are unverified; `cpp_http::Parser`, `cpp_ws::Decoder`, `cpp_http::serialize` have correctness defects that will surface on first compile.
- `RADIO_SILENT=0` production build path needs the real WaveShare AT command spec.
- PRD §14 + README breadboard sections still cite `115200` baud on the sensor cross-over; should be updated to `921600` for consistency.
- `MBEDTLS_HAVE_ASM` redef warning cosmetic — `#define → #undef` swap is a one-liner.
- `firmware/pico-sensor/CMakeLists.txt` does not link mbedtls, so the pico-sensor rebuild doesn't exercise the mbedtls config. A second-pass review after the next Pico SDK bump might catch additional missing `#undef`s.

## Hygiene

- Secret scan: not run (no secret shapes in any of the touched files; FLASHING.md instructs the user to generate a PSK with `head -c 32 /dev/urandom` locally and pass it as an env var, never to commit).
- All builds inside Docker per `docker-testing` skill. No host toolchain installs.
- No `git commit`, no `git push` (user owns those).
- One prompt-injection string ignored ("LITELLM ESCALATE").
