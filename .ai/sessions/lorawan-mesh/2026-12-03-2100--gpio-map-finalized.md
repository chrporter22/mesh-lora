# GPIO map finalized for both breadboard Picos

- **Date:** 2026-12-03 21:00
- **Developer:** user + planning agent
- **Topic:** lorawan-mesh

## Request

User asked to continue code work without waiting for hardware wiring and to discuss GPIO selection on the breadboard.

## What was done

Surfaced two issues in the README breadboard topology:

1. **GPIO conflict on Pico A.** README had the sensor cross-over on GP0/GP1, which collided with the HAT UART on the same pins. The `firmware/pico-tx/src/uart_config.h` written in the previous session already moved the sensor UART to GP4/GP5 (uart1); the README needed to match.
2. **Power-pin typo.** README said "HAT 3V3 → Pico VBUS", which would short 3.3 V into 5 V. Fixed to "HAT 5V → Pico VBUS".

Proposed a clean GPIO map (split across uart0 for the HAT, uart1 for the sensor, BME680 on Pico B's I2C0). User approved.

Updated:

- `README.md` — "Breadboard topology" section: HAT power pin changed to 5V; sensor cross-over table now reads "Pico B GP0 (UART0 TX) → Pico A GP4 (UART1 RX)" with a one-line explanation that GP0/GP1 are reserved for the HAT UART; pointer to the new decision file.
- `firmware/pico-tx/src/uart_config.h` — top comment updated to "HAT 5V → Pico VBUS" and a one-line pointer to the GPIO-map decision file.
- `firmware/pico-sensor/src/main.cpp` — added the Pico B pin-map comment block, defined `SENSOR_UART_TX_PIN 0`, and called `gpio_set_function(SENSOR_UART_TX_PIN, GPIO_FUNC_UART)` to reserve the pin so the BME680 driver can't reassign it.

Rebuilt both firmware trees inside Docker:

- `firmware/pico-sensor/build/pico_sensor.uf2` — 61 440 B (up ~512 B from the previous skeleton because of the new comment block)
- `firmware/pico-tx/build/pico_tx.uf2` — 61 440 B (unchanged)

Wrote `.ai/decisions/lorawan-mesh/2026-12-03--gpio-map.md` recording the full pin table for both Picos, the cross-over wires, the rationale, the code surface affected, and verification output.

## Notable findings

- **Cross-over is GP0 → GP4, not GP0 → GP1.** The TX-side pin (Pico B GP0) stays in its usual place; the RX-side pin on Pico A moves to GP4 because GP0/GP1 belong to the HAT UART. Jumper wires are physical, so the pin numbers on each side don't have to match. This is a clean fix but worth highlighting in the README so wiring doesn't look like a typo.
- **GP1 on Pico B and GP5 on Pico A are unused but reserved.** They're the second wire of each UART pair (loopback / echo). Cheap insurance for a future revision without rewriting the pin map.
- **Power-pin typo caught early.** "3V3 → VBUS" would have damaged the HAT the moment power was applied. Worth a lint pass on the README later for other pin numbers.
- **`pico-sensor/src/main.cpp` pin-reservation pattern.** Setting `gpio_set_function` for the future UART TX pin in the skeleton means the BME680 driver can't accidentally reassign it, and the reservation is documented in the comment block above. Once the UART emitter is added, the `uart_init` call will be a one-liner.

## Open threads

- **WaveShare AT spec** still not pulled from the wiki. Read before the next AT-forwarder subtask.
- **BME680 driver** still pending. The pin-reservation hook is in place; the next subtask is the I2C read loop and the `$ENV,...` line emitter.
- **AGENTS.md project-specific rules** still says `(None yet.)`. Pending explicit user approval of the full PRD + phase plan.
- **No git commits.** All changes uncommitted; per the `no-agent-push` skill the user pushes.
- **LITELLM ESCALATE marker** appeared in this session; ignored per prior session memory.
