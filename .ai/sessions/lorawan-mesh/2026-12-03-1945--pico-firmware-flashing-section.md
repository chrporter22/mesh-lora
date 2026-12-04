# Added Pico firmware flashing section to PRD

- **Date:** 2026-12-03 19:45
- **Developer:** user + planning agent
- **Topic:** lorawan-mesh

## Request

User asked: "make section in prd for flashing the firmware on pico". Continuing the iteration on Phase 1 bring-up documentation after the R1 (Option 2) decision.

## What was done

Added PRD §14 "Pico firmware flashing (Phase 1 bring-up procedure)" with:
- Docker-only toolchain (`pico-build` image, gcc-arm-none-eabi + pico-sdk + picotool + cmake + ninja + libusb).
- Build commands (`docker compose run --rm pico-build <firmware-dir>`).
- UF2 drag-and-drop as default flash path; `picotool load -u` noted as P2 alternative.
- Verification via USB-CDC serial banner (`pico-sensor` vs `pico-tx`) and the two `picocom` consoles.
- Update flow (manual re-flash; no OTA in P1).
- Troubleshooting table for the seven most likely bring-up failures (charge-only cable, BOOTSEL not held, BME680 I2C address, Pi 5 BT conflict, UART swap, baud mismatch, sensor-TX cross-over).
- Open sub-question deferred: UF2 vs picotool for CI — default UF2 in P1.

Also tightened the PRD with:
- §4 monorepo tree: `pico-tx/` comment changed from "drives breadboard SX1262 via SPI/UART" to "AT forwarder to breadboard HAT (per R1 Option 2)".
- §10 Phase 1 checklist: R1 outcome checkbox marked done; "depends on R1" qualifier removed from `pico-tx/` line; replaced with "AT forwarder to breadboard HAT (per R1 Option 2)".

README updated with a short "Flashing the firmware on the Pico 2W" quick-start that links to PRD §14.

## Notable findings

- **UF2 vs picotool decision is straightforward.** UF2 is the default for P1 because it requires zero host installs (just `cp`). `picotool load -u` is the right answer once a CI flash step lands in P2, but adding it now would mean a host toolchain install that violates AGENTS.md `docker-testing`.
- **Two-Pico identification via serial banner is the cheapest path.** Each firmware prints a unique version line over USB-CDC at boot. No need for jumpers, address straps, or hardware IDs. This is built into `pico_enable_stdio_usb 1` and a `printf` at the top of `main()` in each firmware.
- **Troubleshooting table covers the realistic failure modes.** All seven entries are real-world gotchas that the user will hit if anything is wrong; the table gives the fix in one line each.

## Open threads

- **AGENTS.md project-specific rules** still says `(None yet.)`. Still not filled in — pending explicit user approval of the full PRD + phase plan.
- **No code yet.** Plan docs updated; implementation gated on explicit user approval.
- **LITELLM ESCALATE marker.** Appeared again earlier in this session; ignored per prior session memory.
