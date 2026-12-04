# PRD — LoRaWAN Mesh + Live Drift Detection

Repo: `mesh-lora` · Phase plan: P1 hardware/radio/UI · P2 ML pipeline + UI · P3 Telegram/Qwen LLM

## 1. Executive summary

A two-node raw-LoRa mesh (one Pi Pico sensor+TX, one Pi 5 receiver/gateway) feeding a C++ ingest pipeline in Postgres, with a TypeScript live dashboard and a from-scratch C++ ML pipeline (eigen-decomposition → top-3 PCA → Hotelling T² → softmax logistic regression → TF Lite) that scores every packet for cohort drift. Phase 3 layers a local Qwen2.5-Coder-3B-Instruct (llama.cpp Q4_K_M) chatbot behind a Telegram polling bot, fronted by a secrets manager reachable only over a Docker internal network. All services run as memory-conscious Docker microservices on a Pi 5 NVMe base; the C++ services use `liburing` for async I/O (no Python, no scikit-learn).

## 2. Goals and non-goals

### Goals
- One-way raw-LoRa 915 MHz link from a sensor Pico to a Pi 5 gateway with subchannel AES-256-CTR encryption (US-legal, Meshtastic-style).
- Per-packet ingest to Postgres at <50 ms radio→DB latency on SF7/125 kHz.
- Live drift scoring on every packet using a TF Lite model exported from a C++ eigen-PCA → softmax-logreg pipeline.
- Dashboard with Kennedy-style EDA controls, rolling-window backtest, shadow promotion, 3D PCA blob, z-score bars, viridis/dark theme.
- Phase 3: Telegram polling bot that asks a local Qwen2.5-Coder-3B-Instruct (llama.cpp Q4_K_M GGUF) questions about system metrics.
- Zero-trust RBAC; no raw secret ever appears in code, logs, or `.ai/` memory; secrets only flow via the secrets manager over the internal Docker network.

### Non-goals (P1)
- Multi-hop mesh routing (one TX, one RX only; relay is a documented P-stretch).
- LoRaWAN protocol (no OTAA, no DevEui/AppKey, no TTN). AES-256-CTR is a payload-layer construct, not LoRaWAN MAC.
- Mobile clients, push notifications, SMS alerts.
- Any Python in the runtime path.

## 3. Hardware bill of materials

| Item | Qty | Notes |
|---|---|---|
| Raspberry Pi 5, 16 GB | 1 | NVMe base 1 TB, active cooler, ARM Linux, Docker |
| WaveShare SX1262 868/915 MHz LoRaWAN/GNSS HAT (SKU **X003WZ16UJ**) | 2 | One on Pi 5 (40-pin GPIO); one on breadboard via jumpers (see Risk R1) |
| Raspberry Pi Pico 2W | 2 | One TX, one sensor reader |
| Adafruit BME680 breakout | 1 | T/H/P/VOC over I2C on Pico B |
| Breadboard, jumper wires, headers | 1 set | For Pico + breadboard HAT |
| 3.3 V regulator / level shifter (only if needed) | 1 | See §11 R1 |

### Confirmed HAT SKU: X003WZ16UJ
This is the **STM32WLE5-equipped** WaveShare SX1262 LoRaWAN/GNSS HAT. The Pi 5 does **not** drive the SX1262 directly; it talks UART AT commands to the on-board STM32WLE5, which controls the SX1262 internally. WaveShare publishes an AT command set ("LoRaWAN HAT AT command spec v1.x"). This changes the Pi-side driver from a SPI bit-bang to a UART command parser. See §11 R1 for the breadboard implication.

## 4. System architecture

Single monorepo at `/home/cporter/mesh-lora`:

```
mesh-lora/
├── apps/
│   ├── web/                # TS + Vite + Tailwind SPA, browser dashboard
│   ├── gateway/            # TS Node, hand-rolled ws server, JWT auth, fan-out
│   ├── radio/              # C++20 + liburing, SX1262 HAT UART-AT driver → Postgres
│   ├── ml/                 # C++20 + liburing, eigen/PCA/logreg, TF Lite inference
│   ├── llm/                # P3: llama.cpp container, OpenAI-compat HTTP
│   └── telegram/           # P3: TS Node polling bot
├── firmware/
│   ├── pico-tx/            # C++ Pico SDK, AT forwarder to breadboard HAT (per R1 Option 2)
│   └── pico-sensor/        # C++ Pico SDK, BME680 over I2C, UART to pico-tx
├── infra/
│   ├── docker-compose.yml  # all services + reverse proxy + vault
│   ├── caddy/              # reverse proxy, mTLS to internal services
│   └── vault/              # secrets manager config + policies
├── contract/               # TS shared types (per AGENTS.md contract pattern)
├── docs/                   # PRD, wiring, runbooks
└── .ai/                    # memory (per repo-memory skill)
```

### Networking / Docker networks

- `edge` — Caddy reverse proxy only.
- `internal` — gateway, radio, ml, llm, telegram, postgres. No service publishes a port directly to host.
- `secrets` — Vault. Reachable only from services that have a Vault token. Postgres is on `internal` only.
- `pico-net` — bridge from `radio` to USB-serial gateway for firmware load only; not in production.

### Service responsibilities

| Service | Stack | Purpose |
|---|---|---|
| `radio` | C++20, liburing, libgpiod, termios | Opens UART to Pi-side SX1262 HAT, parses AT-event frames, persists to Postgres, emits JSON to local Unix socket |
| `gateway` | TS Node, `ws`, `pg`, `jose` | WebSocket fan-out, JWT auth, Postgres listener → broadcast to UI clients |
| `web` | TS + Vite + Tailwind, three.js | Browser SPA; subscribes to WS, renders dashboard |
| `ml` | C++20, liburing, TF Lite C API | Eigen decomposition (power iteration + deflation), top-3 PCA, Hotelling T², χ² p-values, softmax logreg, TF Lite export, per-packet inference via Unix-socket webhook |
| `llm` (P3) | llama.cpp HTTP server in container | OpenAI-compat `/v1/chat/completions` |
| `telegram` (P3) | TS Node | Long-poll `getUpdates`, format metrics → Qwen → reply |
| `vault` | hashicorp/vault | KV v2, AppRole auth, tokens via Docker network only |
| `caddy` | Caddy 2 | TLS termination, JWT verification, reverse proxy to gateway/web only |

### Hand-rolled HTTP rule

The C++ services (`radio`, `ml`) expose HTTP **only via a hand-rolled async server** built on `liburing` + a minimal HTTP/1.1 parser (~200 lines, copied style to libuv http parsers). No `cpp-httplib`, no `Boost.Beast`. Reason: memory budget on Pi 5 + desire to keep the I/O path observable.

## 5. Radio protocol

### Physical layer
- US915 sub-band 1 (902.3–903.7 MHz), channels 0–7, 125 kHz BW default, SF7 default. Long-range fallback SF10/250 kHz on channel 4.
- TX power: 14 dBm on Pi 5 side (per US915 rules), 14 dBm on Pico side.
- SX1262 packet mode (not LoRaWAN mode). Sync word `0x4D` (matches Meshtastic's public sync word). Preamble length 16.
- Airtime budget per packet ≤ 50 ms at SF7/125 kHz for ≤20-byte payloads.

### Frame format

```
┌─────────┬──────────┬────────────┬──────────┬──────────┬─────────────┬──────┐
│ sync(2) │ hdr_len  │ header     │ nonce(8) │ payload  │ tag(16)     │ crc  │
│ 0x4D..  │  (u8)    │ variable   │          │ (≤64 B)  │ AES-GCM tag │ (u32)│
└─────────┴──────────┴────────────┴──────────┴──────────┴─────────────┴──────┘
```

- `header`: `dst(4) | src(4) | channel_idx(1) | hop_limit(1) | want_ack(1) | packet_id(4)` = 15 bytes.
- `nonce`: 8-byte little-endian counter derived from `packet_id` and `channel_idx`. Per-channel counters; receiver keeps a sliding window to reject replays.
- Encryption: **AES-256-GCM** over `(header || payload)`, key = per-subchannel PSK (32 bytes). GCM tag appended.
- CRC32 over `header || nonce || payload || tag` for radio-layer integrity on top of GCM auth. Belt + suspenders against bit-flips before GCM verification.

### Subchannels

Up to 8 subchannels, indexed 0–7. Each is a `(name, psk_32B)` tuple stored in Vault. Channel 0 ("default") has a build-time placeholder PSK that must be rotated before first TX. Channel rotation is in scope for P1; adding channels is a Vault + firmware-flash operation, not a code change.

## 6. Data model (Postgres)

```sql
CREATE TABLE packets (
  id              BIGSERIAL PRIMARY KEY,
  received_at     TIMESTAMPTZ NOT NULL DEFAULT NOW(),
  source_addr     BIGINT NOT NULL,
  dest_addr       BIGINT,
  channel_idx     SMALLINT NOT NULL DEFAULT 0,
  rssi            INTEGER,
  snr             REAL,
  freq_hz         REAL NOT NULL,
  spreading_factor SMALLINT NOT NULL,
  bandwidth_hz    INTEGER NOT NULL,
  coding_rate     REAL NOT NULL,
  airtime_ms      REAL NOT NULL,
  payload         JSONB NOT NULL,
  payload_bytes   BYTEA NOT NULL,
  crc_ok          BOOLEAN NOT NULL,
  decrypted_ok    BOOLEAN NOT NULL,
  deleted_at      TIMESTAMPTZ
);
CREATE INDEX packets_received_at_idx ON packets (received_at DESC) WHERE deleted_at IS NULL;
CREATE INDEX packets_source_received_idx ON packets (source_addr, received_at DESC) WHERE deleted_at IS NULL;

CREATE TABLE sensor_readings (
  id                BIGSERIAL PRIMARY KEY,
  packet_id         BIGINT NOT NULL REFERENCES packets(id),
  temperature_c     REAL,
  humidity_pct      REAL,
  pressure_hpa      REAL,
  gas_resistance_ohms REAL,
  iaq               INTEGER,
  received_at       TIMESTAMPTZ NOT NULL DEFAULT NOW(),
  deleted_at        TIMESTAMPTZ
);

CREATE TABLE drift_scores (
  id              BIGSERIAL PRIMARY KEY,
  packet_id       BIGINT NOT NULL REFERENCES packets(id),
  received_at     TIMESTAMPTZ NOT NULL DEFAULT NOW(),
  t2_statistic    REAL NOT NULL,
  p_value         REAL NOT NULL,
  drift_label     TEXT NOT NULL CHECK (drift_label IN ('normal','drift_90','drift_95','drift_99')),
  risk_score      REAL NOT NULL,
  latency_ms      REAL NOT NULL,
  model_version   TEXT NOT NULL,
  deleted_at      TIMESTAMPTZ
);

CREATE TABLE model_artifacts (
  id              BIGSERIAL PRIMARY KEY,
  created_at      TIMESTAMPTZ NOT NULL DEFAULT NOW(),
  model_version   TEXT UNIQUE NOT NULL,
  status          TEXT NOT NULL CHECK (status IN ('shadow','champion','archived','failed')),
  tflite_blob     BYTEA,
  metrics         JSONB,
  train_window_start TIMESTAMPTZ,
  train_window_end   TIMESTAMPTZ,
  notes           TEXT,
  deleted_at      TIMESTAMPTZ
);
```

Soft delete only. Multi-tenant is **not** in scope for P1 (single-tenant, single-org); the `(organizationId, deletedAt, …)` index convention from AGENTS.md is still applied at table creation for forward compatibility. RLS is enabled on `packets`, `sensor_readings`, `drift_scores` from day one with a permissive policy stub; the policy tightens in P3 when auth lands.

## 7. ML pipeline

### Inputs and feature vector

Per packet, the live feature vector is:

```
[ rssi (z-score), snr (z-score), airtime_ms (z-score),
  hour_of_day_sin, hour_of_day_cos,
  payload_length, channel_idx,
  temperature_c (z), humidity_pct (z), pressure_hpa (z), gas_resistance_ohms (log-z),
  inter_packet_interval_ms (z), src_addr_hash (one-hot into top-K) ]
```

`z = (x - rolling_mean) / rolling_std` over a 60-minute trailing window per channel. Window state lives in the `ml` service (no external store). Drift detection runs on the **most recent N packets per channel**, not per-packet alone.

### Eigen decomposition from scratch

No LAPACK, no Eigen, no ML pack. Just C++20:

- Covariance matrix Σ ∈ ℝ^(d×d) computed once per training batch.
- Symmetric power iteration with deflation to extract the top-k eigenvectors (k=3 default).
- Each iteration uses liburing-prefetched memory copies for the matrix-vector product.
- Convergence: residual < 1e-8 or 200 iterations.
- Output: 3 eigenvectors (loadings) + 3 eigenvalues.

### PCA projection

`scores = (X - μ) · V₃` where `V₃` is the 3-eigenvector matrix. These are the points rendered in the 3D PCA blob.

### Hotelling T²

`T² = scores · diag(1/λ₁, 1/λ₂, 1/λ₃) · scoresᵀ` for the most-recent window. `T² ~ χ²(k=3)` under H₀. P-value from a hand-rolled `chi2_sf(k=3, T²)` (regularized incomplete gamma).

### Drift labels (supervised target)

- `t² ≤ χ²⁻¹(0.90)` → `normal`
- `χ²⁻¹(0.90) < t² ≤ χ²⁻¹(0.95)` → `drift_90`
- `χ²⁻¹(0.95) < t² ≤ χ²⁻¹(0.99)` → `drift_95`
- `t² > χ²⁻¹(0.99)` → `drift_99`

### Softmax logistic regression

- Input: the PCA scores (3 dims) plus the same 12 z-scored features (15 dims total).
- Architecture: 15 → 32 → 32 → 4 (ReLU, softmax output).
- Trained with mini-batch SGD (lr=1e-3, momentum=0.9, batch=64, 50 epochs).
- Loss: cross-entropy + L2 (1e-4).
- Quantization-aware-aware training (P2 deferred, P3): post-training int8 quant for TF Lite.

### TF Lite export

- FlatBuffers schema hand-written (~50 lines) so the C++ inference path doesn't need the full TFLite schema generator.
- Saved as `model_artifacts.tflite_blob` in Postgres (BYTEA) **and** mirrored to `/var/lib/ml/models/<version>.tflite` on disk for the inference process.

### Per-packet inference

- `radio` writes packet to Postgres and pushes a small JSON envelope over a Unix socket to `ml`.
- `ml` enriches with the rolling z-scores, runs `tflite::Interpreter::Invoke`, writes a row to `drift_scores`, pushes the result back over another Unix socket to `gateway`.
- End-to-end radio→score latency target ≤ 60 ms (excluding airtime).

### Backtest, shadow, watermark (P2 UI controls)

- **Backtest on rolling windows** — train on [t₀, t₀+W], score on [t₀+W, t₀+W+H], slide by H. Default W=24 h, H=1 h.
- **Shadow predict** — every newly trained artifact is registered as `status='shadow'` and runs in parallel on incoming packets without writing to `drift_scores.drift_label`. The UI shows shadow vs champion agreement.
- **Watermark / leave-one-out** — `train_window_end` is the watermark; rows newer than it are excluded from training. Held-out is the last 10% of the training window.
- **Promotion** — shadow → champion only if shadow PR-AUC and drift-label F1 on the holdout both exceed the current champion's metrics. Manual override via UI button (gated by RBAC).

## 8. UI (TypeScript + Vite + Tailwind)

### Layout (single page with tabs)

1. **Live** — packet stream table, RSSI/SNR sparkline, per-channel packet rate.
2. **Drift** — 3D PCA blob (three.js, WebGL), z-score bars for the 3 retained components, current T² + p-value gauge, risk score timeline.
3. **EDA** — Kennedy-style:
   - Distribution histograms per feature (viridis dark theme).
   - Correlation matrix heatmap.
   - Multicollinearity (VIF) ranking.
   - Stationarity (rolling mean/std + ADF-lite KPSS-lite test).
   - Class balance over drift labels.
   - Variable-selection panel: user toggles which features enter the model; choices persist to Postgres.
4. **Backtest** — pick rolling window W and stride H, see per-fold PR-AUC and drift-label F1, side-by-side chart of shadow vs champion.
5. **Settings** — channel rotation, JWT rotation, model promotion.

### Visual conventions

- Background `#0a0a0a`; foreground `#e5e5e5`; accent `#22d3ee` (cyan-400).
- Plot color map: `viridis` (matplotlib ordering: dark purple → yellow).
- All long-running operations (backtest, retrain) stream progress over WebSocket; UI shows a progress bar with cancel button (RBAC-gated).

### WebSocket protocol

Single `/ws` endpoint on the gateway. JSON envelopes:

```ts
type Envelope =
  | { t: 'packet'; data: PacketView }
  | { t: 'drift'; data: DriftScoreView }
  | { t: 'backtest_progress'; data: { fold: number; total: number; metrics: {...} } }
  | { t: 'backtest_done'; data: { run_id: string } }
  | { t: 'model_promoted'; data: { version: string } };
```

## 9. Security model

### Networks
- `edge` ← Caddy only, ports 443/80 on host.
- `internal` ← all backend services; no host port.
- `secrets` ← Vault only.
- `pico-net` ← USB-serial for firmware load only; not in production.

### Auth
- User → UI: short-lived JWT issued by an `auth` endpoint in the gateway after username/password check against Vault-stored bcrypt hash. JWT lifetime 15 min, refresh 24 h.
- UI → gateway (`/ws`): JWT in `Authorization: Bearer`. Gateway verifies with key from Vault.
- Service-to-service: mTLS via Caddy-generated certs (one CA, one cert per service, rotated every 30 d).
- Vault auth: AppRole. Each service gets a wrapped token at start. Tokens are never written to disk; they live in `/run/secrets/<service>/token` (tmpfs).

### Secrets
- Stored only in Vault KV v2.
- Referenced by name in `contract/` and code; never by value.
- Vault policy: each service sees only the keys it needs (least privilege).
- Telegram bot token: stored under `secret/telegram/bot_token`; only `telegram` service can read it.

### Audit and redaction
- All C++ and TS loggers pass through a structured logger that masks values matching the `secret-hygiene` skill regex before writing.
- No service ever calls `printenv`, `cat .env`, `curl -v`, or `docker inspect` with credential exposure in logs.
- `.ai/sessions/` and `.ai/decisions/` never contain raw values; only masked labels per `pii-redaction` skill.

## 10. Phase plan

### Phase 1 — Hardware, radio, UI (live stream)
- [ ] Hardware bring-up: confirm both X003WZ16UJ HATs enumerate on Pi 5 + breadboard, see STM32 UART AT responses.
- [x] Decide R1 outcome (see §11) and write wiring doc. *(Resolved 2026-12-03 → Option 2.)*
- [ ] `firmware/pico-sensor/`: BME680 driver over I2C (Pico SDK), UART TX to pico-tx at 921600 baud.
- [ ] `firmware/pico-tx/`: AT forwarder to breadboard HAT (per R1 Option 2), AES-256-GCM encrypt, frame TX.
- [ ] `apps/radio/`: C++20 liburing service, UART AT parser for Pi-side HAT, Postgres writer, Unix-socket emitter.
- [ ] `apps/gateway/`: TS Node WS server, Postgres listener, JSON envelope broadcast.
- [ ] `apps/web/`: TS + Vite + Tailwind, "Live" tab only, packet table + sparklines.
- [ ] `infra/docker-compose.yml`: radio + gateway + web + postgres + caddy, all on internal network.
- [ ] End-to-end smoke: BME680 reading → pico-tx → radio → gateway → web → visible in browser within 200 ms of airtime.

### Phase 2 — ML pipeline + dashboard
- [ ] `apps/ml/`: eigen decomposition, PCA, Hotelling T², χ² p-values, softmax logreg, TF Lite export, per-packet inference.
- [ ] Postgres `drift_scores` and `model_artifacts` populated live.
- [ ] Web UI: "Drift" tab (3D PCA blob, z-score bars, gauge).
- [ ] Web UI: "EDA" tab (Kennedy-style panels).
- [ ] Web UI: "Backtest" tab (rolling windows, shadow vs champion).
- [ ] Scheduled retrain (every 6 h by default) with watermark.
- [ ] Promotion flow: shadow → champion gated by holdout metrics + manual RBAC button.

### Phase 3 — Telegram + Qwen LLM
- [ ] Create Telegram bot via @BotFather (token goes straight to Vault).
- [ ] `apps/telegram/`: TS Node polling bot, formatting system metrics summary, calling `llm`.
- [ ] `apps/llm/`: llama.cpp container, `Qwen2.5-Coder-3B-Instruct` Q4_K_M GGUF, OpenAI-compat HTTP on internal network.
- [ ] Reverse proxy / Caddy adds `/v1/chat/completions` route, JWT-protected.
- [ ] Tighten RLS on Postgres for multi-user access.
- [ ] End-to-end: Telegram message → bot → metrics fetch → Qwen → reply.

## 11. Risks and mitigations

### R1 — X003WZ16UJ is STM32-based; breadboard topology mismatch  *(RESOLVED 2026-12-03 → Option 2)*
**Risk (was):** The HAT on the breadboard can't be plugged into a Pico the way it plugs into a Pi.
**Resolution:** User confirmed the breadboard SX1262 is the WaveShare SX1262 LoRaWAN/GNSS HAT (X003WZ16UJ, STM32WLE5) — the same SKU as the Pi 5 HAT. pico-tx will drive the HAT over UART using a minimal AT-command forwarder. No extra purchase; jumper cables and GPIO pin extenders cover the 4-wire link.
**Mitigation now fixed (Option 2):**
- **Wiring (4 wires between Pico-tx and HAT):** 3V3 → VBUS, GND → GND, HAT UART_TX → Pico GP1 (RX), HAT UART_RX → Pico GP0 (TX). HAT sits on a 2×20 female header on the breadboard.
- **Firmware (`firmware/pico-tx/`):** tiny AT forwarder. Reads `$ENV,...` NMEA lines from `pico-sensor` over UART, formats a WaveShare AT send command, awaits the HAT's TX-DONE response, loops. No SPI bring-up on the Pico side; no STM32 firmware rewrite.
- **Asymmetry (intentional):** Pi 5 side drives its HAT over UART AT (gateway driver in `apps/radio/`); Pico side drives its HAT over UART AT (forwarder in `firmware/pico-tx/`). Both sides use the same SX1262 chip with the same frame format (PRD §5); the only difference is which MCU speaks AT to the STM32WLE5.
**Open sub-questions for R1 (sub-plan):**
- Confirm WaveShare AT command-set version (likely "LoRaWAN HAT AT command spec v1.x").
- Confirm HAT default baud (typical 9600 or 115200) and any one-time init AT commands to switch the on-board STM32WLE5 from LoRaWAN MAC mode to raw-LoRa mode (or whether the AT layer hides this).
- Confirm sync-word configurability (PRD §5 calls for `0x4D`); if hard-coded to LoRaWAN's `0x34`, document the deviation.

### R2 — BME680 I2C address collision
**Risk:** Adafruit BME680 default I2C address is `0x77`; if anything else on the breadboard is on `0x77` they collide.
**Mitigation:** SDO pin strapped to set `0x76` if needed. pico-sensor firmware tries `0x77` then `0x76` at boot.

### R3 — Pi 5 UART conflict with Bluetooth
**Risk:** Pi 5 UART0 is multiplexed with BT. Disabling BT to free UART0 is a common gotcha.
**Mitigation:** Set `dtparam=krnbt=off` in `/boot/firmware/config.txt` and use UART0 (`/dev/ttyAMA0`) for the HAT. Documented in the wiring README.

### R4 — Duty-cycle / FCC rules
**Risk:** US915 is unregulated on duty cycle but FCC still requires a reasonable dwell-time. Sustained >50% duty on one channel can be flagged.
**Mitigation:** Firmware enforces a per-channel max 1% duty via a sliding window in the TX state machine.

### R5 — Secrets in logs
**Risk:** A C++ `std::cout << token` or a TS `console.log(process.env)` can leak.
**Mitigation:** Build-time `#define LOG_REDACT 1` and a runtime redactor applied by the structured logger (per `secret-hygiene` skill). CI grep for `console.log(process.env`, `std::cout.*token`, `fmt::print.*key` patterns.

### R6 — TF Lite C runtime is large
**Risk:** The TF Lite static library adds ~2 MB to `apps/ml`.
**Mitigation:** Build TF Lite with `BUILD_SHARED_LIBS=ON`, strip debug, `-Os -fvisibility=hidden`. Acceptable for Pi 5 NVMe.

### R7 — Qwen on Pi 5 thermal throttling
**Risk:** Sustained 8 tok/s inference on Pi 5 with active cooler is OK for short bursts but the user reports prior CPU-bound runs.
**Mitigation:** Qwen container pinned to low-priority nice, max 4 threads. UI shows "LLM busy" when the queue is full. Active cooler PWM ramp is monitored by the `radio` service as a side metric.

## 12. Open questions

- OQ1. ~~Confirm the breadboard HAT strategy (R1, options 1/2/3).~~ **Resolved 2026-12-03 → R1 Option 2 (HAT on breadboard via AT forwarder).** See decision file.
- OQ2. Confirm preferred Postgres version (recommend 16).
- OQ3. Confirm Vault (recommend `hashicorp/vault:1.16`) vs Bitnami Sealed Secrets for the secrets manager.
- OQ4. Multi-tenant in P3? (Recommendation: no, single-tenant.)
- OQ5. WebSocket auth: local-only behind Caddy mTLS, or expose via Tailscale? (Recommendation: Tailscale for the user; Caddy mTLS for service-to-service.)
- OQ6. Channel rotation UI in P1 or P2? (Recommendation: P2 — P1 ships with one hard-coded channel.)

## 13. Definition of done (per phase)

**P1 DoD**
- A BME680 reading on the breadboard produces a row in `packets` within 200 ms of airtime.
- The browser dashboard shows the row with RSSI/SNR.
- All services start from a single `docker compose up` on the Pi 5.
- No raw secret appears in `git grep` of the repo.

**P2 DoD**
- A newly trained TF Lite artifact is registered as shadow, scored on incoming packets, and promotable to champion with a one-click UI action.
- The 3D PCA blob renders at >30 FPS in Chrome on the Pi 5.
- Backtest over a 24 h synthetic window completes in <2 min.

**P3 DoD**
- A Telegram message ("what's the current drift rate?") returns a Qwen-generated answer within 10 s on the Pi 5.
- The Telegram bot token is never visible to the agent, never committed, never logged.

## 14. Pico firmware flashing (Phase 1 bring-up procedure)

Reproducible Docker-based build and USB flash of `firmware/pico-tx/` and `firmware/pico-sensor/` to the two Pico 2W boards. Detailed runbook for the firmware bring-up.

### Toolchain (Docker only)

Per AGENTS.md `docker-testing` skill — no host toolchain installs. All builds run inside a single `pico-build` Docker image.

- Base image: `debian:bookworm-slim`
- Installed in image: `gcc-arm-none-eabi`, `pico-sdk` (pinned commit, recorded in `infra/Dockerfile.pico-toolchain`), `picotool`, `cmake`, `ninja-build`, `libusb-1.0-0-dev`
- Image exposes one script: `pico-build <firmware-dir>` which runs `cmake -G Ninja -B build -S .` and `ninja -C build` inside the firmware directory.

### Build

```bash
docker compose run --rm pico-build firmware/pico-tx
docker compose run --rm pico-build firmware/pico-sensor
```

Outputs:
- `firmware/pico-tx/build/pico_tx.uf2`
- `firmware/pico-sensor/build/pico_sensor.uf2`

Each `CMakeLists.txt` follows the standard Pico SDK layout (`pico_sdk_init`, `target_link_libraries(... pico_stdlib ...)`, `pico_enable_stdio_usb 1` for the serial console banner).

### Flash (USB, UF2 drag-and-drop)

UF2 is the default flash path — no host dependencies beyond `cp` and a USB cable with data lines.

1. Hold the BOOTSEL button on the Pico while plugging the USB cable into the host. The Pico enumerates as a mass-storage device named `RPI-RP2`.
2. Copy the UF2 onto the drive:
   ```bash
   cp firmware/pico-sensor/build/pico_sensor.uf2 /media/$USER/RPI-RP2/
   ```
   The Pico reboots automatically into the new firmware.
3. Identify which Pico is which via the USB-CDC serial banner (see Verification).

### Flash (alternative: picotool)

`picotool load -u <uf2>` works over the same USB cable without the BOOTSEL dance. Requires `picotool` and udev rules on the host. Deferred to P2 unless a CI flash step lands; not used in P1.

### Verification after flash

1. Plug Pico B (sensor) into USB, open a serial console:
   ```bash
   picocom /dev/ttyACM0 -b115200
   # expect: pico-sensor v<version> followed by periodic $ENV,T=...,H=...,P=...,G=...,IAQ=... lines
   ```
2. Plug Pico A (TX) into USB, open a second serial console:
   ```bash
   picocom /dev/ttyACM1 -b115200
   # expect: pico-tx v<version>, then AT echo from the HAT as each sensor line is forwarded
   ```
3. **Identifying the Picos:** each firmware prints a distinct version banner at boot (`pico-tx` vs `pico-sensor`). If you can't tell which physical Pico is which, hold BOOTSEL on each in turn and check the serial output of the other.

### Update flow (P1)

Manual re-flash via USB. No OTA, no remote push. Version bumps are tracked in `firmware/<x>/CHANGELOG.md` and re-tagged in `firmware/<x>/CMakeLists.txt` (`PROJECT_VERSION`).

### Troubleshooting

| Symptom | Likely cause | Fix |
|---|---|---|
| Pico not detected as mass storage | USB cable is charge-only | swap for a data-capable cable |
| `picotool: unable to find RP2 device` | Pico not in BOOTSEL mode | hold BOOTSEL while plugging USB |
| BME680 read returns `0xFF...` | I2C address mismatch (PRD §11 R2) | `firmware/pico-sensor` tries `0x77` then `0x76`; check which address the breakout is strapped to |
| HAT not responding to AT on Pi 5 side | BT still on, conflicting with UART0 | verify `dtparam=krnbt=off` in `/boot/firmware/config.txt` and reboot |
| HAT not responding to AT on Pico side | UART TX/RX swapped, or baud wrong | swap the two UART wires; confirm baud against `firmware/pico-tx/src/uart_config.h` |
| No `$ENV,...` lines on Pico A | Pico B not running, or TX/RX cross-over wrong | check `pico-sensor` serial console; verify GP0↔GP1 cross-over (Pico B TX → Pico A RX) |

### Open sub-question (deferred)

- Decide between UF2 (default) and `picotool load` for CI. **Default: UF2 for P1**, revisit in P2 if a CI flash step lands.
