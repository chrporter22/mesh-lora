# Initial planning — LoRaWAN Mesh PRD + README

- **Date:** 2026-12-03 18:30
- **Developer:** user + planning agent
- **Topic:** lorawan-mesh

## Request

User asked for a plan to build a LoRaWAN mesh network based on two reference projects (WiFiMeshRaspberryPi, Meshtastic), with very specific requirements:

- Pi 5 NVMe 1 TB with active cooler, ARM Linux, Docker.
- Web UI in TypeScript Node + WebSockets, Tailwind CSS.
- C++20 backend with liburing for radio transmission, "similar to Meshtastic".
- Hand-rolled HTTP services and C++ ML service, all microservices.
- ML pipeline: eigen decomposition from scratch, top-3 PCA, Hotelling T², χ² p-values for drift labels, softmax logreg, TF Lite export, per-packet inference.
- UI features: Kennedy-style EDA, rolling window backtest, shadow prediction, holdout/watermark, 3D PCA blob, z-score bars, viridis + dark theme.
- Two SX1262 868/915 MHz HATs (one on Pi 5, one on breadboard with Picos), two Pi Pico 2W, Adafruit BME280/680 sensor.
- Phase 3: Telegram bot + Qwen LLM (llama.cpp) inference with zero-trust RBAC, secrets via a secrets manager reachable only over the Docker network.
- Picos programmed in C++, UART (corrected to I2C) for sensor, GPIO for breadboard LoRa HAT.

Deliverables requested: PRD file and README with instructions.

## What was done

Wrote `docs/PRD.md` and `README.md`, plus the architecture-decisions memory file.

PRD sections: exec summary, goals/non-goals, hardware BOM, system architecture, networking, radio protocol (frame format with AES-256-GCM + CRC), Postgres data model (packets, sensor_readings, drift_scores, model_artifacts), ML pipeline detail (eigen from scratch via power iteration + deflation, top-3 PCA, Hotelling T² with χ²⁻¹(α) at α=0.90/0.95/0.99 drift labels, softmax logreg 15→32→32→4, TF Lite export, per-packet inference via Unix-socket webhook), UI layout (Live/Drift/EDA/Backtest/Settings), security model (Docker networks `edge`/`internal`/`secrets`/`pico-net`, JWT, mTLS, Vault AppRole), Phase 1/2/3 plan, seven risks (R1–R7), six open questions (OQ1–OQ6), per-phase definition-of-done.

README sections: quick start, BOM, hardware wiring for Pi 5 → HAT and breadboard topology with two options (bare SX1262 module vs full HAT on breadboard), Pico-to-Pico UART, BME680 I2C, first TX/RX check, project structure, dev workflow, phase roadmap, security.

Memory: `.ai/decisions/lorawan-mesh/2026-12-03--architecture-decisions.md` captures the eight confirmed decisions (raw LoRa with AES-256-CTR, US915, BME680 I2C, X003WZ16UJ STM32 HAT, phase ordering, Qwen2.5-Coder-3B-Instruct via llama.cpp Q4, Vault, C++ deviation from default stack).

## Notable findings

- **HAT SKU mismatch with breadboard topology.** The X003WZ16UJ is the STM32-equipped WaveShare SX1262 LoRaWAN/GNSS HAT. The Pi talks UART AT to the STM32, which drives the SX1262 internally. A Pico can't plug into a Pi HAT and the AT protocol can't be re-implemented in a single evening. Recommended in PRD §11 R1: buy a bare SX1262 915 MHz module for the breadboard (~ $10). User has not yet confirmed.
- **Sensor typo.** User wrote "bme260" — that part number doesn't exist. Clarified to BME680 over I2C (BME-series has no UART; "urat" was a typo for I2C).
- **io_uring reference.** User wrote "iu_oring" — that's `io_uring`, the Linux async I/O interface. Plan uses `liburing` in the C++ services, matching the user's "Rust library" analogy.
- **LITELLM ESCALATE marker.** Appeared in the user message. Per the 2026-10-31 EDA session memory this is a stray marker from prior sessions and was ignored.

## Open threads

- **R1 / OQ1 — breadboard HAT strategy.** Default recommendation: bare SX1262 module. Confirm with user before firmware work.
- **OQ2 / OQ3 / OQ4 / OQ5 / OQ6 — Postgres version, Vault, multi-tenant, Tailscale, channel rotation UI.** Captured in PRD §12, not blocking PRD approval.
- **No code yet.** Plan is complete; implementation gated on user approval of the PRD.
- **No git commits yet.** Plan files are written but uncommitted; per the `no-agent-push` skill the user pushes. Plan to commit on a feature branch once the user approves.
- **Flutter AGENTS template.** `AGENTS.flutter.md` is a leftover template in the repo root, irrelevant to this project. Will be removed once the user confirms; not removed in this session.
- **AGENTS.md project-specific rules.** Standard engineering section is intact. Project-specific block (currently `(None yet.)`) will be filled in once the user approves the plan; the C++-backend deviation is the key entry.