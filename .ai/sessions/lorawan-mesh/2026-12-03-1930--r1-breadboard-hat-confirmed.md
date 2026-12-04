# R1 breadboard HAT strategy resolved → Option 2

- **Date:** 2026-12-03 19:30
- **Developer:** user + planning agent
- **Topic:** lorawan-mesh

## Request

User asked for plan status and clarified PRD §11 R1: they don't want to buy a standalone SX1262 module. They have jumper cables and GPIO pin extenders and want to wire the SX1262 they already own to the Picos on the breadboard.

## What was done

Confirmed via Q&A that the breadboard-side SX1262 is the WaveShare SX1262 LoRaWAN/GNSS HAT (X003WZ16UJ, STM32WLE5) — the same SKU as the Pi 5 HAT. This resolves PRD §11 R1 to Option 2: HAT on breadboard via AT forwarder, no purchase.

Updated:
- `docs/PRD.md` §11 R1 — replaced mitigation block with Option 2 confirmation, noted 4-wire wiring and AT-forwarder firmware path, listed open sub-questions.
- `docs/PRD.md` §12 OQ1 — marked resolved.
- `README.md` "Breadboard topology" — swapped Option A/B to make HAT + AT forwarder the primary path; bare-module path demoted to "Alternative".
- `.ai/decisions/lorawan-mesh/2026-12-03--architecture-decisions.md` — appended R1 → Option 2 decision.

## Notable findings

- **Asymmetric control path is fine.** Pi 5 side and Pico side both end at the same SX1262 chip with the same register set. The difference is which MCU speaks AT to the on-board STM32WLE5: Pi 5 (gateway driver in `apps/radio/`) vs Pico (forwarder in `firmware/pico-tx/`). Frame format in PRD §5 is unchanged. Symmetric SX1262 register-level config (frequency, SF, BW, sync word, AES-256-GCM key) is the responsibility of the AT layer on each side, not the application code.
- **Jumper cables + GPIO pin extenders cover Option 2.** Only 4 wires between Pico TX and HAT (3V3, GND, UART_TX, UART_RX). No level shifter needed if the HAT's UART is already 3.3 V (typical for STM32WLE5).
- **Sub-plan for Option 2:** read the WaveShare "LoRaWAN HAT AT command spec v1.x" to confirm exact command names, default baud, and any one-time init sequence. Build a pico-tx AT forwarder in ~200-400 LOC. Validate by listening on the Pi 5 side for the first packet.
- **BOM is unchanged.** PRD §3 and README both already list "2 WaveShare SX1262 LoRaWAN/GNSS HATs (one on Pi 5, one on breadboard)" — Option 2 fits that line item with no edit needed.

## Open threads

- **WaveShare AT spec — read and pin down command set.** Blocker for firmware work but not for PRD approval. The agent should pull the spec from the WaveShare wiki at the start of the implementation session.
- **Sync-word configurability.** PRD §5 sets sync word `0x4D`. Confirm the AT layer exposes this (or whether it's hard-coded to LoRaWAN's `0x34`).
- **STM32WLE5 mode.** If the on-board MCU defaults to LoRaWAN MAC mode, the AT command to switch to raw-LoRa register mode (or to send a raw payload via AT) needs to be identified.
- **AGENTS.md project-specific rules** still says `(None yet.)`. Should be filled in once the user approves the full PRD + phase plan; the C++-backend deviation and the AT-forwarder firmware path are the key entries.
- **No code yet.** Plan updates complete; implementation gated on explicit user approval of the PRD + phase plan.
- **LITELLM ESCALATE marker.** Appeared again in this session. Per prior session memory this is a stray marker from prior sessions and was ignored.
