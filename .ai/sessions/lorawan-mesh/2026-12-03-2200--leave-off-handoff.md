# Leave-off handoff — Phase 1 paused at first push

- **Date:** 2026-12-03 22:00
- **Developer:** user + planning agent
- **Topic:** lorawan-mesh

## Request

User asked for a leave-off point written to the session files so the work can be picked up later. This is a deliberate pause; the user is shifting focus to hardware bring-up.

## Where we are

**Phase 1 plan: approved.** PRD `docs/PRD.md` and `README.md` are the source of truth. Architecture decisions in `.ai/decisions/lorawan-mesh/`. Phase 2 and Phase 3 are documented but explicitly out of scope per PRD §10.

**Code: scaffolded.** Toolchain and two firmware skeletons build clean. The four C++20 services (`apps/radio/`, `apps/gateway/`, `apps/web/`, `apps/ml/`) are **not started** — they are the next large body of work after firmware is validated against real hardware.

**Git: pushed.** One commit on `main`, remote `origin → https://github.com/chrporter22/mesh-lora.git`, commit `b8c1926`. 36 files in the tree; no secrets, no build artifacts, no Flutter templates. Pre-push scan ran clean.

**Hardware: not yet wired.** The user is on the bench next; nothing has been powered on.

## What was done (this is durable, do not redo)

### Plan and decisions
- `docs/PRD.md` — full PRD with §11 R1 resolved to **Option 2** (HAT on breadboard via AT forwarder, no extra purchase).
- `README.md` — quick start, BOM, breadboard wiring, PRD §14 flashing runbook pointer, current status table, six next steps for the user.
- `.ai/decisions/lorawan-mesh/2026-12-03--architecture-decisions.md` — eight architecture decisions (raw LoRa + AES-256-CTR, US915, BME680 I2C, X003WZ16UJ HAT, phase ordering, Qwen2.5-Coder-3B-Instruct via llama.cpp, Vault, C++ deviation from default stack).
- `.ai/decisions/lorawan-mesh/2026-12-03--gpio-map.md` — full pin table for both Picos + cross-over wires, recorded as a decision.

### Toolchain
- `infra/Dockerfile.pico-toolchain` — Debian bookworm + Pico SDK 2.0.0 + CMake 3.31.6 (pinned because Debian's 3.25.1 has ASM-build issues and CMake 4.x drops mbedtls compatibility) + arm-none-eabi toolchain.
- `infra/pico-build.sh` — entrypoint; takes a firmware directory.
- `infra/docker-compose.yml` — `pico-build` service with `HOST_UID`/`HOST_GID` env vars so build artifacts are owned by the host user.

### Firmware skeletons
- `firmware/pico-sensor/CMakeLists.txt` + `src/main.cpp` — I2C0 initialized on GP4/GP5, UART0 TX pin (GP0) reserved via `gpio_set_function` so the BME680 driver cannot reassign it. **No BME680 driver yet.**
- `firmware/pico-tx/CMakeLists.txt` + `src/main.cpp` + `src/uart_config.h` — HAT UART on `uart0` (GP0/GP1), sensor UART on `uart1` (GP4/GP5). Both initialized, idle loop. **No AT forwarder loop yet.**

### Hygiene
- `.gitignore` — secrets, build outputs (`**/build/`, `*.uf2`, `*.elf`, `*.bin`, `*.hex`, `*.map`), Pico SDK fetched sources (`**/pico-sdk/`, `**/_deps/`), editor/OS noise, leftover Flutter template (`AGENTS.flutter.md`, `rules-site/`).
- `.dockerignore` — keeps Docker build context small (`.git/`, build outputs, `.claude/`, `.ai/`, secrets, leftover template).
- `git ls-files` + `git grep` clean for the secret-prefixes list from the `secret-hygiene` skill.

## What's NOT done

- **Firmware drivers.** No BME680 I2C read loop, no `$ENV,...` line emitter, no AT forwarder, no AES-256-GCM encryption, no frame formatting. All of this is on the bench-first list.
- **C++20 services.** `apps/radio/` (liburing + UART AT parser + Postgres writer + Unix-socket emitter), `apps/gateway/` (TS Node WS fan-out), `apps/web/` (TS + Vite + Tailwind dashboard), `apps/ml/` (eigen from scratch + PCA + T² + TF Lite).
- **`contract/`.** No shared TypeScript types yet — needs to be created when the TS side lands, per AGENTS.md "API Contract Is the Single Source of Truth".
- **Production Docker stack.** `infra/docker-compose.yml` only has the `pico-build` service. The radio/gateway/web/ml/postgres/caddy/vault services are not yet wired in.
- **AGENTS.md "Project-Specific Rules"** still says `(None yet.)`. The C++ backend deviation, the AT-forwarder firmware path, the GPIO map are the key entries to add — pending explicit user approval of the full PRD + phase plan.
- **No CI.** No `.github/workflows/`. No automated lint/build/test yet.

## Hardware state (user owns this)

- Pi 5 HAT: **not wired**. Bring-up step is `dtparam=krnbt=off` in `/boot/firmware/config.txt` + reboot + `picocom /dev/ttyAMA0 -b115200` + `AT` should return `OK`.
- Breadboard HAT + Picos + BME680: **not wired**. Wire per `.ai/decisions/lorawan-mesh/2026-12-03--gpio-map.md`. The 2×20 female header sits the HAT on the breadboard; 4 wires (5V, GND, UART TX, UART RX) to Pico A; BME680 to Pico B via I2C0 GP4/GP5; one cross-over jumper from Pico B GP0 to Pico A GP4.

## Open sub-questions (block firmware work, not plan work)

- **WaveShare AT spec.** Pull from the wiki. Pin down: default baud (placeholder in `firmware/pico-tx/src/uart_config.h` is 115200), sync-word configurability (PRD §5 needs `0x4D`; if hard-coded to LoRaWAN's `0x34`, document the deviation), exact send-command shape (`AT+SEND=<chan>,<len>,<hex>` is the common guess).
- **STM32WLE5 mode.** Confirm whether the on-board MCU defaults to LoRaWAN MAC mode and what AT command switches it to raw-LoRa register mode.
- **Pi 5 UART / BT conflict.** Verify `dtparam=krnbt=off` actually frees UART0 cleanly on the user's Pi 5 image.

## Concrete next steps for the user (in order)

1. **Wire the Pi 5 HAT.** `dtparam=krnbt=off`, reboot, `picocom /dev/ttyAMA0 -b115200`, `AT` → `OK`.
2. **Wire the breadboard** per the GPIO map decision file. Mount the second HAT on a 2×20 female header. BME680 to Pico B I2C0. Cross-over from Pico B GP0 to Pico A GP4. 5V from Pico A VBUS to HAT 5V pin (not 3V3 — see the typo fix in the README).
3. **Flash the UF2s** per PRD §14: hold BOOTSEL, copy `firmware/pico-sensor/build/pico_sensor.uf2` to one Pico, `firmware/pico-tx/build/pico_tx.uf2` to the other.
4. **Verify both banners** over USB-CDC. `picocom /dev/ttyACM0 -b115200` should print `pico-sensor v0.1.0-DEV fw=BME680-i2c` + the I2C config line; `picocom /dev/ttyACM1 -b115200` should print `pico-tx v0.1.0-DEV fw=AT-forwarder` + the UART config lines.
5. **Read the WaveShare AT spec.** Unblocks the AT forwarder.
6. **Approve the next code subtask** (BME680 driver or AT forwarder) when ready to resume.

## Notable findings (carry into the next session)

- **`pico_sdk_init.cmake` MUST be included before `project()`** in any new firmware tree's `CMakeLists.txt`. Skipping this and the system compiler wins, the cross-toolchain never applies, and you get `CMAKE_ASM_COMPILE_OBJECT not set`. Comment in `firmware/pico-sensor/CMakeLists.txt` flags this.
- **Pin map lives in the decision file, not in code.** `firmware/pico-tx/src/uart_config.h` and `firmware/pico-sensor/src/main.cpp` link to it. If pins change, update the decision file first, then the code, then the README.
- **Git author email** is `cporter1993@gmail.com`. Switch to GitHub noreply (`<id>+<user>@users.noreply.github.com`) for future commits if you want to hide it; rewriting the single existing commit is rarely worth it.
- **Leftover Flutter template** (`AGENTS.flutter.md`, `rules-site/`) is in the working tree, `.gitignore`d, not committed. `rm -rf` whenever you want to clean it up.

## How to resume

Open the repo, run `git pull` if working from another machine, then in order:

1. `docker compose -f infra/docker-compose.yml build pico-build` (or just `docker compose build`).
2. Follow the six concrete next steps above.
3. When you want to resume code work, approve one of: **BME680 driver** in `firmware/pico-sensor/`, or **AT forwarder** in `firmware/pico-tx/`, or **pull the WaveShare AT spec first** (recommended before AT forwarder).
4. Re-read this file + `.ai/decisions/lorawan-mesh/2026-12-03--gpio-map.md` + PRD §10 (Phase 1 checklist) + PRD §14 (flashing runbook) before changing code.

## Open threads

- Phase 1 firmware drivers (BME680, AT forwarder, AES-256-GCM) pending.
- Four C++20 services pending.
- `contract/` types pending.
- Production Docker stack pending.
- AGENTS.md project-specific rules pending explicit PRD approval.
- CI pending.
- Flutter template cleanup (`AGENTS.flutter.md`, `rules-site/`) optional.
- No retraining, no model promotion, no Telegram, no Qwen — those are P2/P3 and out of scope.
