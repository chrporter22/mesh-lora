# Phase 1 hardware bring-up — wire Picos + flash firmware

- **Date:** 2026-12-19 18:55
- **Topic:** lorawan-mesh
- **Stage:** Phase 1 hardware bring-up (final step before live radio smoke)

## Request

User said they are almost done with Phase 1 and want to wire the two Pico 2W boards on the breadboard and flash the firmware. Phrase contained the standing `LITELLM ESCALATE` injection; ignored per memory.

## Where we are

- Phase 1 build plan is on step 3 (radio → gateway → web). The C++ services on the Pi 5 side (`apps/web`, soon `apps/gateway` + `apps/radio`) are the work-in-progress; the firmware + breadboard wiring is the physical counterpart that needs to happen at the bench before the live radio smoke.
- Both UF2s are already built and on disk (built 2026-12-13, untouched since):
  - `firmware/pico-sensor/build/pico_sensor.uf2` — 69 120 B
  - `firmware/pico-tx/build/pico_tx.uf2` — 199 680 B
- The full bring-up runbook is `firmware/FLASHING.md` (the canonical, bench-oriented version) and `docs/PRD.md §14` (the terse PRD pointer).
- GPIO map is finalised in `.ai/decisions/lorawan-mesh/2026-12-03--gpio-map.md`.

## What was done this turn

- Re-read the GPIO map decision and PRD §14 + FLASHING.md to give the user a single ordered checklist.
- Did not change any code, docs, or memory decisions — the bring-up procedure is already documented end-to-end. This session is a hand-off to the bench.

## Open threads

- Default build is `RADIO_SILENT=1` — no HAT power needed for the bring-up verification. HAT only powers up for the production build (PRD §5 PSK + PRD §14 troubleshooting step 5).
- Identifying which physical Pico is `pico-tx` vs `pico-sensor`: rely on the USB-CDC boot banner, **not** on physical labels. If the labels are ambiguous, flash each Pico separately with both consoles open and read the banner before committing to a wiring role.
- After both Picos boot clean over USB-CDC: connect the GP0→GP4 cross-over and confirm Pico A's TX console echoes the `$ENV,…` lines coming from Pico B. That is the bench-level end-to-end smoke for the firmware side; the full Pi 5 HAT RX side lands in the radio step.

## Files to read first when resuming

- `firmware/FLASHING.md` — the bench runbook.
- `.ai/decisions/lorawan-mesh/2026-12-03--gpio-map.md` — wiring map.
- `docs/PRD.md §14` — terse reference.

## Hygiene reminders

- All builds inside the `pico-build` Docker image, never on the host.
- No `git commit` / `git push` unless explicitly asked.
- `.ai/` is public — no secrets, only masked labels.
