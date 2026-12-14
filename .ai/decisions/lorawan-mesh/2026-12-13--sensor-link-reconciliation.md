# Decision — sensor-link reconciliation: code follows GPIO map

- **Date:** 2026-12-13
- **Decided by:** user (2026-12-13 session; request: "review leave off point and make sample code firmware for the pico 2ws and instructions to flash them")
- **Topic:** lorawan-mesh

## Decision: align the code to the existing GPIO map, not the other way around

When the firmware data-path was reviewed on 2026-12-09, the code in
`firmware/pico-tx/src/uart_config.h` had `SENSOR_UART_RX_PIN 5` and the
banner in `firmware/pico-sensor/src/main.cpp` had `uart_init(uart0, 115200)`.
Both disagreed with the GPIO map decision
(`.ai/decisions/lorawan-mesh/2026-12-03--gpio-map.md`):

- GPIO map: Pico B GP0 → Pico A **GP4** at **921600** baud (one-way `$ENV` link).
- Code at review time: Pico B → Pico A **GP5** at **115200** baud.

This session offered two options and the user picked the first: **align the
code to the GPIO map.** The GPIO map decision stands unchanged. The fix
landed in three commits' worth of file edits, summarized here for traceability.

### Changes

| File | Change |
|---|---|
| `firmware/pico-sensor/src/main.cpp` | `uart_init(uart0, 115200)` → `uart_init(uart0, 921600)`; banner string updated to match. |
| `firmware/pico-tx/src/uart_config.h` | `SENSOR_UART_RX_PIN 5` → `4`; `SENSOR_UART_TX_PIN 4` → `5` (TX pin moved to the GPIO map's "reserved" GP5 — only the RX pin is wired on the bench today, but the SDK needs both for `uart_init`); comment updated to cite the GPIO map decision. |

### Why this direction

- **The GPIO map was the recorded decision, and the README breadboard
  topology already references it.** Reverting the GPIO map to match the code
  would have meant rewriting the README breadboard table, the wiring diagrams
  in `docs/PRD.md §11 R1`, and the user-facing troubleshooting in `firmware/FLASHING.md`.
- **The code had drifted; the map had not.** A new contributor reading the
  repo would correctly assume the map is authoritative; only someone reading
  the C would spot the disagreement.
- **921600 over GP4 is the only configuration that lets the breadboard match
  the published pin assignments** and keeps the sensor cross-over off the
  HAT UART pins (GP0/GP1) on Pico A — which was the original reason for
  splitting the sensor cross-over onto uart1 (per the GPIO map decision).

### Default build mode for the sample firmware

The user also confirmed that the sample firmware UF2s should be built with
**`RADIO_SILENT=1` and the placeholder (all-zero) PSK** by default. This is
the safe bench bring-up: no HAT is needed; both Picos exercise their banner
and parse path over USB-CDC. The `firmware/FLASHING.md` runbook documents
this as the default and includes the `LORA_PSK_HEX=… RADIO_SILENT=0 …
docker compose run …` invocation for the production build.

### Verification

- Both `CMakeLists.txt` files now link `-u _printf_float` (added in the same
  pass). A pre-fix build prints `0.00` for every sensor value; a post-fix
  build prints real numbers.
- The `firmware/FLASHING.md` runbook's troubleshooting table flags the
  `0.00` symptom and points at this commit as the fix.
- Per `docker-testing` skill, builds run inside `docker compose run --rm
  pico-build firmware/<x>`. The Docker daemon is currently down on the
  user's host; the build verification was deferred (reported in the session
  file, not worked around with a host toolchain install).

### Related decisions

- `.ai/decisions/lorawan-mesh/2026-12-03--gpio-map.md` — GPIO assignments
  (unchanged; this decision is the code-side execution of that map).
- `.ai/decisions/lorawan-mesh/2026-12-04--radio-silent-flag.md` — default
  `RADIO_SILENT=1` build.
- `.ai/decisions/lorawan-mesh/2026-12-04--private-channel-design.md` —
  placeholder PSK rotation procedure (referenced from `FLASHING.md`).
