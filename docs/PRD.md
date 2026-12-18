# PRD — LoRaWAN Mesh + Live Drift Detection

Repo: `mesh-lora` · Phase plan: P1 hardware/radio/UI · P2 ML pipeline + UI · P3 Telegram/Qwen LLM + Operational Intelligence

## 1. Executive summary

A two-node raw-LoRa mesh (one Pi Pico sensor+TX, one Pi 5 receiver/gateway) feeding a C++ ingest pipeline in Postgres, with a TypeScript live dashboard and a from-scratch C++ ML pipeline (eigen-decomposition → top-3 PCA → Hotelling T² → softmax logistic regression → TF Lite) that scores every packet for cohort drift. Phase 3 adds an Operational Intelligence layer: a local Qwen2.5-Coder-3B-Instruct model (llama.cpp Q4_K_M) running behind a C++ agent orchestration service and a C++ Telegram bot. The agent provides two-way Telegram communication (inbound questions, outbound automated incident notifications, follow-up investigations) using an allowlisted set of read-only tools that query the existing C++ services. Qwen interprets structured evidence but never performs authoritative statistical calculations, security decisions, or autonomous infrastructure modifications. All services run as memory-conscious Docker microservices on a Pi 5 NVMe base; the C++ services use `liburing` for async I/O (no Python, no scikit-learn, no Node).

## 2. Goals and non-goals

### Goals
- One-way raw-LoRa 915 MHz link from a sensor Pico to a Pi 5 gateway with subchannel AES-256-CTR encryption (US-legal, Meshtastic-style).
- Per-packet ingest to Postgres at <50 ms radio→DB latency on SF7/125 kHz.
- Live drift scoring on every packet using a TF Lite model exported from a C++ eigen-PCA → softmax-logreg pipeline.
- Dashboard with Kennedy-style EDA controls, rolling-window backtest, shadow promotion, 3D PCA blob, z-score bars, viridis/dark theme.
- Phase 3: a C++ agent orchestration service that invokes Qwen2.5-Coder-3B-Instruct (llama.cpp Q4_K_M GGUF) over an OpenAI-compat HTTP API to interpret drift events, system health, model changes, and runbooks.
- Phase 3: a C++ Telegram bot supporting inbound natural-language questions, slash commands, follow-up questions referencing recent incidents, and outbound automated notifications for drift, infrastructure, model, and radio events.
- Phase 3: persistent incident records, notification delivery tracking, and bounded conversation metadata.
- Zero-trust RBAC; no raw secret ever appears in code, logs, or `.ai/` memory; secrets only flow via the secrets manager over the internal Docker network. Telegram bot tokens stay in Vault; the agent never reads Vault directly; Qwen never reads any secret.

### Non-goals (P1)
- Multi-hop mesh routing (one TX, one RX only; relay is a documented P-stretch).
- LoRaWAN protocol (no OTAA, no DevEui/AppKey, no TTN). AES-256-CTR is a payload-layer construct, not LoRaWAN MAC.
- Mobile clients, push notifications, SMS alerts.
- Any Python in the runtime path.
- Any Node/Bun/Deno in the runtime path.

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
│   ├── web/                # C++20 + liburing HTTP server, serves Vite build + REST API
│   ├── web-frontend/       # TS + Vite + Tailwind SPA source, built to apps/web/public/
│   ├── gateway/            # C++20 + liburing WebSocket server, JWT auth, fan-out
│   ├── radio/              # C++20 + liburing, SX1262 HAT UART-AT driver → Postgres
│   ├── ml/                 # C++20 + liburing, eigen/PCA/logreg, TF Lite inference
│   ├── agent/              # P3: C++20 + liburing, Qwen orchestration, tool allowlist, prompt templates
│   ├── telegram/           # P3: C++20 + liburing polling bot, Telegram Bot API client
│   └── llm/                # P3: llama.cpp container, OpenAI-compat HTTP
├── firmware/
│   ├── pico-tx/            # C++ Pico SDK, AT forwarder to breadboard HAT (per R1 Option 2)
│   └── pico-sensor/        # C++ Pico SDK, BME680 over I2C, UART to pico-tx
├── libs/
│   ├── cpp_http/           # hand-rolled HTTP/1.1 parser + liburing async server
│   ├── cpp_ws/             # hand-rolled RFC 6455 WebSocket frame codec
│   ├── cpp_log/            # NDJSON structured logger with redactor
│   └── cpp_telegram/       # hand-rolled HTTPS client for Telegram Bot API
├── infra/
│   ├── docker-compose.yml  # all services + reverse proxy + vault
│   ├── caddy/              # reverse proxy, mTLS to internal services
│   └── vault/              # secrets manager config + policies
├── contract/               # C++ headers (canonical) + TS mirror for Vite frontend
├── docs/                   # PRD, wiring, runbooks
└── .ai/                    # memory (per repo-memory skill)
```

### Networking / Docker networks

- `edge` — Caddy reverse proxy only.
- `internal` — web, gateway, radio, ml, agent, telegram, llm, postgres. No service publishes a port directly to host.
- `secrets` — Vault. Reachable only from services that have a Vault token. Postgres is on `internal` only.
- `pico-net` — bridge from `radio` to USB-serial gateway for firmware load only; not in production.

### Service responsibilities

| Service | Stack | Purpose |
|---|---|---|
| `radio` | C++20, liburing, libgpiod, termios | Opens UART to Pi-side SX1262 HAT, parses AT-event frames, persists to Postgres, emits JSON to local Unix socket |
| `gateway` | C++20, liburing, libpqxx | WebSocket fan-out (hand-rolled RFC 6455 frame codec), JWT auth (HS256 via libjwt or hand-rolled), Postgres LISTEN/NOTIFY → broadcast to UI clients |
| `web` | C++20, liburing | Serves the static Vite build from `apps/web-frontend/dist/` mounted into the container; serves REST API for non-stream endpoints (auth, settings, backtest control). Static file serving is `sendfile(2)` over the liburing SQ. |
| `web-frontend` | TS + Vite + Tailwind, three.js | Browser SPA; subscribes to gateway WS, renders dashboard. Built once at image-build time; runtime is a static asset bundle served by `web`. |
| `ml` | C++20, liburing, TF Lite C API | Eigen decomposition (power iteration + deflation), top-3 PCA, Hotelling T², χ² p-values, softmax logreg, TF Lite export, per-packet inference via Unix-socket webhook |
| `agent` (P3) | C++20, liburing, libpqxx, libcurl | Qwen orchestration: intent routing, bounded context assembly, allowlisted read-only tool execution, prompt templates, response caching, duplicate suppression, graceful LLM-unavailable handling. Owns the `incidents` / `notifications` / `agent_conversations` writes. |
| `telegram` (P3) | C++20, liburing, libpqxx, libcurl | Long-poll `getUpdates` over HTTPS, inbound message handling, slash commands, outbound notification delivery. Bot token pulled from Vault at startup. Routes all LLM-touching requests to `agent`. |
| `llm` (P3) | llama.cpp HTTP server in container | OpenAI-compat `/v1/chat/completions`. Runs Qwen2.5-Coder-3B-Instruct Q4_K_M. No Vault access. |
| `vault` | hashicorp/vault | KV v2, AppRole auth, tokens via Docker network only |
| `caddy` | Caddy 2 | Reverse proxy to `web`/`gateway` only; serves browser-facing cert (`tls internal` Caddy CA, self-signed, LAN-only) and issues service-to-service mTLS certs from a local CA. ACME + DNS-01 ACME block commented out for future. |

### Hand-rolled HTTP rule

Every C++ service that accepts HTTP (`radio`, `ml`, `gateway`, `web`, `telegram`) exposes HTTP **only via a hand-rolled async server** built on `liburing` + a shared minimal HTTP/1.1 parser (~200 lines, copied style to libuv http parsers). No `cpp-httplib`, no `Boost.Beast`, no `uWebSockets`. Reason: memory budget on Pi 5 + desire to keep the I/O path observable. The same parser is shared between all C++ services via a small `cpp_http` library at `libs/cpp_http/`.

### Shared code organization (C++)

Two top-level trees hold code shared between the microservices:

- **`libs/`** — linked C++ libraries. Each subdirectory is a static or header-only library that services `target_link_libraries(... cpp_xxx ...)`. Currently four: `cpp_http` (HTTP/1.1 parser + liburing async server), `cpp_ws` (RFC 6455 WebSocket frame codec), `cpp_log` (NDJSON structured logger with redactor), `cpp_telegram` (hand-rolled HTTPS client for the Telegram Bot API). New shared infrastructure (e.g. mTLS helpers, postgres pool, JSON codec) lands here.
- **`contract/`** — header-only C++ types. The canonical API contract: envelopes, request/response DTOs, WebSocket message shapes. Services `#include "contract/envelope.h"` directly — there is no need for the TS-style "frontend canonical + backend mirror" pattern in a C++-only world. A small hand-maintained TS mirror at `contract/web/` is kept so the Vite frontend can import the same type names; mirror updates are hand-copied, no codegen.

The split exists because the two concerns are different:

- **`libs/`** is *behavior* — code that does work (parsing, logging, sending HTTP requests).
- **`contract/`** is *shape* — types that cross service boundaries (Envelope, PacketView, DriftScoreView).

Combining them would force every service to link infrastructure it doesn't need just to include a type it does need. Keeping them separate means `contract/*.h` is purely header-only and cheap to include; `libs/cpp_*` are linked only by services that actually use them.

### WebSocket

`gateway` speaks WebSocket (RFC 6455) on a single `/ws` endpoint. Frame codec is hand-rolled (~150 lines) using the same `liburing` async pattern as the HTTP parser — no `uWebSockets`, no `libwebsockets`. Each connected client gets a server-driven coroutine that pumps `packet` / `drift` / `backtest_*` / `model_promoted` envelopes.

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
-- Auth (P1; PRD §9 user login). Single-tenant for P1/P2; multi-tenant
-- deferred to P3. organization_id is a stub column set to a single
-- constant for P1/P2 and indexed in step 6 alongside (organization_id,
-- deleted_at, ...) once multi-tenant policy lands.
CREATE TABLE users (
  id              BIGSERIAL PRIMARY KEY,
  username        TEXT UNIQUE NOT NULL,
  bcrypt_hash     TEXT NOT NULL,         -- $2b$<cost>$<salt><hash> from glibc crypt_r
  organization_id TEXT NOT NULL DEFAULT 'org_default',
  created_at      TIMESTAMPTZ NOT NULL DEFAULT NOW(),
  last_login_at   TIMESTAMPTZ,
  deleted_at      TIMESTAMPTZ
);
CREATE INDEX users_org_idx ON users (organization_id, deleted_at) WHERE deleted_at IS NULL;

-- RLS enabled from day one with a permissive stub; policies tighten in
-- P3 when auth lands and the JWT subject drives per-user visibility.
ALTER TABLE users ENABLE ROW LEVEL SECURITY;
CREATE POLICY users_permissive ON users FOR ALL USING (true) WITH CHECK (true);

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

### P3 incident / notification / conversation tables

```sql
CREATE TABLE incidents (
  id              BIGSERIAL PRIMARY KEY,
  incident_uuid   UUID UNIQUE NOT NULL,
  created_at      TIMESTAMPTZ NOT NULL DEFAULT NOW(),
  updated_at      TIMESTAMPTZ NOT NULL DEFAULT NOW(),
  event_type      TEXT NOT NULL,
  severity        TEXT NOT NULL,
  status          TEXT NOT NULL DEFAULT 'open',
  channel_idx     SMALLINT,
  packet_id       BIGINT REFERENCES packets(id),
  drift_score_id  BIGINT REFERENCES drift_scores(id),
  model_version   TEXT,
  context         JSONB NOT NULL DEFAULT '{}',
  ai_summary      TEXT,
  resolution_notes TEXT,
  deleted_at      TIMESTAMPTZ
);
CREATE INDEX incidents_created_at_idx ON incidents (created_at DESC) WHERE deleted_at IS NULL;
CREATE INDEX incidents_event_type_idx ON incidents (event_type, created_at DESC) WHERE deleted_at IS NULL;

CREATE TABLE notifications (
  id              BIGSERIAL PRIMARY KEY,
  incident_id     BIGINT REFERENCES incidents(id),
  created_at      TIMESTAMPTZ NOT NULL DEFAULT NOW(),
  channel         TEXT NOT NULL DEFAULT 'telegram',
  recipient_id    TEXT NOT NULL,
  severity        TEXT NOT NULL,
  message         TEXT NOT NULL,
  delivery_status TEXT NOT NULL DEFAULT 'pending',
  attempts        INTEGER NOT NULL DEFAULT 0,
  last_attempt_at TIMESTAMPTZ,
  delivered_at    TIMESTAMPTZ,
  error_code      TEXT,
  deleted_at      TIMESTAMPTZ
);
CREATE INDEX notifications_status_idx ON notifications (delivery_status, created_at) WHERE deleted_at IS NULL;

CREATE TABLE agent_conversations (
  id                BIGSERIAL PRIMARY KEY,
  conversation_uuid UUID UNIQUE NOT NULL,
  telegram_user_id  TEXT NOT NULL,
  created_at        TIMESTAMPTZ NOT NULL DEFAULT NOW(),
  updated_at        TIMESTAMPTZ NOT NULL DEFAULT NOW(),
  expires_at        TIMESTAMPTZ,
  context           JSONB NOT NULL DEFAULT '{}',
  deleted_at        TIMESTAMPTZ
);
CREATE INDEX agent_conversations_user_idx ON agent_conversations (telegram_user_id, updated_at DESC) WHERE deleted_at IS NULL;
```

Conversation storage is bounded and **must not** contain secrets, Vault tokens, authentication credentials, or raw encryption keys. `ai_summary` is plain prose (no embedded secrets); `context` is a structured JSON envelope assembled by the agent (no raw secrets). P3 writes to these tables happen inside `apps/agent/` (incidents, notifications) and `apps/telegram/` (session metadata).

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

## 8. UI (Vite/React frontend served by C++ HTTP)

The browser SPA is a TypeScript + Vite + Tailwind project under `apps/web-frontend/`. It is built once at image-build time (Vite output → static bundle). The `apps/web/` C++ service serves that bundle over `sendfile(2)` and handles non-stream REST endpoints. Streaming endpoints (`backtest_progress`, `backtest_done`, `model_promoted`) are pushed over the gateway WebSocket — the browser never opens a long-poll connection to `web`.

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
5. **AI Assistant (P3)** — natural-language input box; renders the response with an explicit "AI generated — verify with source data" banner. Allowed questions are routed by `apps/agent/` to the appropriate allowlisted tools and (when needed) Qwen. The dashboard distinguishes authoritative system measurements (sourced from `radio` / `ml` / `postgres`) from AI-generated prose (sourced from `apps/agent/`).
6. **Incidents (P3)** — incident timeline, event severity, affected channel, related model version, drift statistics, AI-generated explanation, suggested investigation steps, resolution status. Severity color follows the same viridis-dark theme.
7. **Notification settings (P3)** — Telegram recipient authorization, notification categories, severity thresholds, cooldown, quiet hours, daily health summaries, notification delivery status.
8. **Settings** — channel rotation, JWT rotation, model promotion.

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

### Browser-facing TLS

Caddy handles two distinct cert concerns; they are not the same cert and are managed separately:

- **Browser-facing cert (today).** Caddy serves a cert from its own internal CA (`tls internal` directive). Works for any LAN hostname (`mesh-lora`, `mesh-lora.local`, `pi5`, etc.). Browser shows a one-time warning; the user accepts once. Zero cost, zero third-party dependency, zero public exposure.
- **Browser-facing cert (future, ACME-ready).** The Caddyfile ships a commented-out ACME block using DNS-01 challenge. Activating it requires (a) a public domain on a registrar that exposes a DNS API Caddy supports, (b) rebuilding the Caddy image with `--with github.com/caddy-dns/<provider>` baked in, (c) populating `secret/caddy/dns_api_token` in Vault, (d) uncommenting the block. No architectural rework — only config + image rebuild when/if the project needs public exposure.

**External access path: SSH tunnel only.** Friend-sharing is via `ssh -L 8443:localhost:443 you@<pi-lan-ip>` from the friend's laptop. The browser hits `https://localhost:8443`; SSH provides wire encryption; the self-signed cert warning fires once on the friend's machine and is accepted. The Pi 5 has no inbound ports forwarded on the home router; Caddy binds only to the LAN interface and to loopback.

### Two-tier cert model summary

| Cert | Issuer | Audience | Today | Future |
|---|---|---|---|---|
| Browser-facing | Caddy internal CA (self-signed) | User's browser, friend's browser (via SSH tunnel) | active | stays as fallback if ACME flip reverses |
| Service-to-service | Caddy local CA, rotated 30 d | Inter-service calls on the `internal` Docker network | active | unchanged |
| Public-facing (ACME + DNS-01) | Let's Encrypt / ZeroSSL | Public internet browsers | inactive, Caddyfile ready | flips on if a domain is ever purchased |

No `certbot`, no Python, no Cloudflare dependency in any mode. Caddy's Go-native ACME client is used when the ACME block is active.

### Secrets
- Stored only in Vault KV v2.
- Referenced by name in `contract/` and code; never by value.
- Vault policy: each service sees only the keys it needs (least privilege).
- Telegram bot token: stored under `secret/telegram/bot_token`; only `telegram` service can read it.
- Telegram user allowlist: stored under `secret/telegram/authorized_users` (a JSON array of `telegram_user_id` strings). Only `telegram` service can read it.

### Agent authorization (P3)

The `agent` service exposes its tool surface only over a JWT-protected internal HTTP endpoint. Every tool call goes through a fixed allowlist (see §10 Phase 3 capability table). The agent validates:

- Caller identity (mTLS cert + JWT subject).
- Tool name is in the static allowlist.
- Tool arguments match the tool's typed schema (zod-equivalent hand-rolled validator in C++).
- Result size is bounded before being passed to Qwen.

Qwen is forbidden from calling tools directly. The agent intercepts Qwen's tool-request output, validates it, executes the tool, and feeds the result back into the next LLM turn. This is the only path through which Qwen can read system data.

### Telegram user enrollment (P3)

Telegram users must be explicitly authorized before the bot responds. Initial enrollment flow:

1. Operator logs into the dashboard, opens Settings → Telegram.
2. Operator initiates pairing: the dashboard calls `apps/agent/` (or directly writes to `secret/telegram/authorized_users` via a Caddy-mTLS-protected endpoint) with a desired `telegram_user_id`.
3. New user sends `/start` to the bot; the bot checks `secret/telegram/authorized_users` and acknowledges.
4. Unauthorized users receive a generic "not authorized" message and no system information.

The allowlist is rotated via the same Vault path as rotation of other secrets. Bot tokens never appear in logs, conversation history, or incident records.

### Audit and redaction
- All C++ services use a shared structured logger (`libs/cpp_log/` emitting NDJSON to stdout) that masks values matching the `secret-hygiene` skill regex before writing. The Vite frontend is the only TS surface left and emits no logs at runtime.
- No service ever calls `printenv`, `cat .env`, `curl -v`, or `docker inspect` with credential exposure in logs.
- `.ai/sessions/` and `.ai/decisions/` never contain raw values; only masked labels per `pii-redaction` skill.

## 10. Phase plan

### Phase 1 — Hardware, radio, UI (live stream)
- [ ] Hardware bring-up: confirm both X003WZ16UJ HATs enumerate on Pi 5 + breadboard, see STM32 UART AT responses.
- [x] Decide R1 outcome (see §11) and write wiring doc. *(Resolved 2026-12-03 → Option 2.)*
- [ ] `firmware/pico-sensor/`: BME680 driver over I2C (Pico SDK), UART TX to pico-tx at 921600 baud.
- [ ] `firmware/pico-tx/`: AT forwarder to breadboard HAT (per R1 Option 2), AES-256-GCM encrypt, frame TX.
- [ ] `libs/cpp_http/`: shared hand-rolled HTTP/1.1 parser + liburing async server (~200 lines parser, used by every C++ service that accepts HTTP).
- [ ] `libs/cpp_log/`: shared NDJSON structured logger with redactor.
- [ ] `apps/radio/`: C++20 liburing service, UART AT parser for Pi-side HAT, Postgres writer, Unix-socket emitter.
- [ ] `apps/gateway/`: C++20 liburing WebSocket server, hand-rolled RFC 6455 codec, Postgres LISTEN/NOTIFY, JWT auth, JSON envelope broadcast.
- [ ] `apps/web/`: C++20 liburing HTTP server, serves `apps/web-frontend/dist/` via `sendfile(2)`, plus REST endpoints for auth and settings.
- [ ] `apps/web-frontend/`: TS + Vite + Tailwind, "Live" tab only, packet table + sparklines.
- [ ] `infra/docker-compose.yml`: radio + gateway + web + postgres + caddy, all on internal network.
- [ ] End-to-end smoke: BME680 reading → pico-tx → radio → gateway → web-frontend → visible in browser within 200 ms of airtime.

### Phase 2 — ML pipeline + dashboard
- [ ] `apps/ml/`: eigen decomposition, PCA, Hotelling T², χ² p-values, softmax logreg, TF Lite export, per-packet inference.
- [ ] Postgres `drift_scores` and `model_artifacts` populated live.
- [ ] `apps/web/`: REST endpoints for backtest control (start/cancel/progress), model promotion (POST `/api/models/<ver>/promote`).
- [ ] `apps/web-frontend/`: "Drift" tab (3D PCA blob, z-score bars, gauge).
- [ ] `apps/web-frontend/`: "EDA" tab (Kennedy-style panels).
- [ ] `apps/web-frontend/`: "Backtest" tab (rolling windows, shadow vs champion).
- [ ] Scheduled retrain (every 6 h by default) with watermark.
- [ ] Promotion flow: shadow → champion gated by holdout metrics + manual RBAC button.

### Phase 3 — Telegram + Qwen LLM + Operational Intelligence

#### 10.1 Executive objective

Phase 3 introduces a locally hosted Qwen2.5-Coder-3B-Instruct model as the natural-language intelligence and operational assistance layer for the LoRa mesh monitoring system. Qwen operates through a dedicated `llm` inference container (llama.cpp) and a new C++ `agent` orchestration service. The system supports two-way Telegram communication:

- **Inbound:** users send questions, commands, and requests through Telegram. The bot retrieves authorized system context, invokes Qwen via the agent, and returns an answer.
- **Outbound:** system events (drift detections, infrastructure warnings, model changes, scheduled health summaries) automatically generate Telegram notifications.
- **Interactive:** users reply to notifications, request further investigation, ask follow-up questions, and request historical comparisons.

Qwen is not responsible for authoritative statistical calculations, security decisions, or autonomous infrastructure modifications. It interprets structured evidence supplied by the existing C++ services and produces explanations, investigations, and recommendations. The LLM must never become a dependency of the real-time radio-to-ML inference path.

#### 10.2 New service architecture

`apps/agent/` is a new C++ service. File tree:

```
apps/agent/
├── CMakeLists.txt
├── include/
│   ├── agent.h
│   ├── router.h
│   ├── context/
│   │   ├── packet_context.h
│   │   ├── drift_context.h
│   │   ├── model_context.h
│   │   ├── radio_context.h
│   │   └── infrastructure_context.h
│   ├── tools/
│   │   ├── get_drift_summary.h
│   │   ├── get_feature_statistics.h
│   │   ├── get_pca_explanation.h
│   │   ├── get_model_comparison.h
│   │   ├── get_packet_history.h
│   │   ├── get_channel_health.h
│   │   ├── get_system_health.h
│   │   ├── get_latency_breakdown.h
│   │   └── get_incident_history.h
│   ├── notifications/
│   │   ├── event_router.h
│   │   ├── notification_builder.h
│   │   ├── deduplication.h
│   │   └── delivery.h
│   └── policy/
│       ├── permissions.h
│       └── tool_allowlist.h
├── src/
│   ├── agent.cpp
│   ├── router.cpp
│   ├── context/
│   │   ├── packet_context.cpp
│   │   ├── drift_context.cpp
│   │   ├── model_context.cpp
│   │   ├── radio_context.cpp
│   │   └── infrastructure_context.cpp
│   ├── tools/
│   │   ├── get_drift_summary.cpp
│   │   ├── get_feature_statistics.cpp
│   │   ├── get_pca_explanation.cpp
│   │   ├── get_model_comparison.cpp
│   │   ├── get_packet_history.cpp
│   │   ├── get_channel_health.cpp
│   │   ├── get_system_health.cpp
│   │   ├── get_latency_breakdown.cpp
│   │   └── get_incident_history.cpp
│   ├── notifications/
│   │   ├── event_router.cpp
│   │   ├── notification_builder.cpp
│   │   ├── deduplication.cpp
│   │   └── delivery.cpp
│   └── policy/
│       ├── permissions.cpp
│       └── tool_allowlist.cpp
└── prompts/
    ├── analyst.md
    ├── investigator.md
    ├── operator.md
    └── notification.md
```

`apps/telegram/` updated file tree:

```
apps/telegram/
├── CMakeLists.txt
├── include/
│   ├── polling.h
│   ├── commands.h
│   ├── message_handler.h
│   ├── notification_handler.h
│   └── session_manager.h
└── src/
    ├── polling.cpp
    ├── commands.cpp
    ├── message_handler.cpp
    ├── notification_handler.cpp
    └── session_manager.cpp
```

Shared lib added to support Telegram + agent:

- `libs/cpp_telegram/` — hand-rolled HTTPS client for the Telegram Bot API (`getUpdates`, `sendMessage`, `answerCallbackQuery`). Uses `libs/cpp_http/` for parsing and libcurl for the TLS socket; no JS-style SDK.

Service responsibilities:

| Service | Responsibility |
|---|---|
| `llm` | Runs Qwen through llama.cpp and exposes OpenAI-compatible inference API |
| `agent` | Intent routing, context assembly, approved tool execution, response generation, incident persistence, notification dispatch |
| `telegram` | Telegram polling, inbound messages, outbound notifications, session management |
| `ml` | Authoritative statistical analysis, PCA, Hotelling T², drift classification |
| `radio` | Radio telemetry, packet ingestion, link statistics |
| `gateway` | WebSocket distribution and dashboard integration |
| `postgres` | Historical data, incidents, notification records, conversation metadata |

The Telegram bot must not contain duplicated AI orchestration logic. All LLM requests, tool selection, context assembly, and response generation must pass through `agent`.

#### 10.3 Qwen model configuration

Initial model:

- Model: `Qwen2.5-Coder-3B-Instruct`
- Quantization: GGUF `Q4_K_M`
- Runtime: llama.cpp (containerized, no Node, no Python)
- Interface: OpenAI-compatible HTTP API on the internal Docker network
- Hosting: local Raspberry Pi 5 NVMe
- CPU threads: maximum 4
- Scheduling: low-priority CPU scheduling (`nice` + cgroup quota)
- Concurrent generation: maximum 1–2 requests
- Context size: configurable, initially 4096–8192 tokens subject to memory testing
- Network: internal Docker network only

Model configuration must be adjustable without changing application code. The agent service must support:

- Request timeouts.
- Bounded context assembly.
- Queue limits.
- Response caching.
- Duplicate request suppression.
- Graceful handling when the LLM is unavailable.
- Model version tracking.

Qwen must never be called synchronously from the radio ingestion or per-packet inference path.

#### 10.4 Qwen operational capabilities

Qwen provides the following capabilities through approved, read-only system tools. Each tool is implemented as a C++ function in `apps/agent/src/tools/` and registered in `apps/agent/src/policy/tool_allowlist.cpp`. The agent validates the schema before each call.

**Capability A — Drift investigation.** Triggered by `drift_90` / `drift_95` / `drift_99`, configurable sustained drift conditions, or user-requested investigation. Qwen receives the drift classification, Hotelling T² statistic, p-value, risk score, affected channel, current feature statistics, PCA scores and loadings, model version, comparison against the training baseline, and relevant historical readings. Qwen produces a human-readable drift explanation, identifies the most significant contributing feature deviations, notes channel-specific observations, compares with previous time windows, suggests investigation steps, and reports confidence and evidence limitations. Output is stored as an incident investigation record and can be delivered through Telegram. Qwen does not independently calculate or modify the drift classification.

**Capability B — Natural-language EDA assistant.** Users ask questions about the existing EDA dashboard. The agent retrieves the relevant statistical outputs from `ml` and Postgres. Qwen explains the results in natural language. All numerical calculations come from the existing C++ statistical pipeline or validated query endpoints — Qwen never computes them itself.

**Capability C — Model comparison and promotion review.** Qwen provides a human-readable review of shadow and champion models. Inputs: model versions, training windows, PR-AUC, drift-label F1, holdout metrics, feature configuration, model agreement, distribution changes. Output: champion-vs-shadow comparison, performance changes, potential degradation, feature distribution differences, possible overfitting indicators when supported by available metrics, and promotion considerations. Qwen **cannot** promote a model, change champion status, modify model artifacts, bypass holdout validation, or override the existing promotion gates. Promotion remains governed by the existing deterministic ML evaluation and RBAC-controlled UI.

**Capability D — Infrastructure operations assistant.** Qwen interprets system health metrics from the Pi 5 and Docker services (CPU, thermal, RAM, container memory/CPU, LLM queue depth, LLM inference latency, Postgres write latency, radio ingestion latency, ML inference latency, service availability). Qwen provides evidence-based diagnostic explanations and suggested troubleshooting steps. Infrastructure metrics are collected independently of Qwen (from the existing C++ services and Docker stats endpoint) so system monitoring continues when the LLM is offline.

**Capability E — Radio-link diagnostics.** Qwen analyzes historical radio telemetry (RSSI, SNR, airtime, packet reception statistics, packet gaps, channel index, spreading factor, bandwidth, coding rate, frequency, sensor readings, historical link performance). Produces link-health summaries, channel comparisons, historical trend explanations, potential causes of degraded reception, and suggested diagnostic procedures. Qwen is advisory only — radio configuration changes require explicit authenticated operator action.

**Capability F — Sensor fault diagnosis.** Qwen interprets unusual combinations of sensor readings (constant values, humidity without environmental variation, implausible gas resistance, intermittent unavailability, divergence from historical patterns). Produces suspected-fault explanations. All suspected faults are labeled as hypotheses, not confirmed hardware failures.

**Capability G — Historical incident search.** Users ask about previous events. The agent retrieves relevant incident records, drift scores, packet history, and model metadata. Qwen summarizes with timestamps and model versions.

**Capability H — Runbook assistant.** Qwen answers operational questions using approved repository documentation and runbooks (`docs/`, radio troubleshooting, firmware flashing, Docker deployment, ML model training, Vault and security runbooks, incident resolution records). The agent distinguishes documented procedures from generated suggestions and cites the relevant documentation file or section when available. Qwen must never retrieve or expose secret values from Vault.

**Capability I — Automated incident summaries.** Significant system events automatically generate persistent incident summaries (incident ID, event timestamp, event category, severity, affected channel/service, related packet IDs, related drift-score IDs, model version, relevant telemetry, Qwen-generated explanation, suggested investigation steps, resolution status, operator notes). Incident summaries are delivered to Telegram and viewable in the web dashboard.

**Capability J — Model changelog generation.** When a new model artifact is created or promoted, Qwen generates a human-readable summary (previous version, new version, training window, changed features, performance differences, holdout results, significant distribution changes, promotion status). The summary is informational and does not modify model metadata or promotion state.

#### 10.5 Two-way Telegram messaging

**Inbound.** The Telegram bot supports natural-language questions, follow-up questions, historical investigation, drift investigation, infrastructure diagnostics, model comparison, radio-link diagnostics, runbook lookup, and system health summaries.

Example conversation (illustrative; no actual values):

```
USER: What's the current drift rate?

BOT: Current drift summary:

Channel 0:
- Normal: 92%
- Drift 90: 5%
- Drift 95: 2%
- Drift 99: 1%

Total observations: 1,240

The latest observation is drift_95.

Would you like me to investigate the affected features?

USER: Yes, investigate.

BOT: The recent window shows elevated humidity
variability compared with the training baseline.

RSSI remains relatively stable.

Recommended next step:
Compare the last 60 minutes of sensor
readings against the previous training window.
```

**Outbound automatic notifications.** The system proactively sends Telegram notifications when configured events occur. Default notification triggers:

| Event | Default behavior |
|---|---|
| Drift 90 | Log and optionally notify |
| Drift 95 | Send Telegram notification |
| Drift 99 | Immediate high-priority notification |
| Sustained drift | Notify after configured persistence threshold |
| Radio-link degradation | Notify on configured threshold |
| Sensor anomaly | Notify on configured threshold |
| Packet reception degradation | Notify on configured threshold |
| ML inference latency degradation | Notify on configured threshold |
| CPU thermal throttling | Notify |
| High memory utilization | Notify |
| Postgres write failure | Immediate notification |
| ML service unavailable | Immediate notification |
| LLM service unavailable | Notify through non-LLM fallback |
| Model training completed | Send training summary |
| Shadow model registered | Send comparison summary |
| Model promoted | Send promotion notification |
| Scheduled health report | Send daily summary |

Thresholds, severity, cooldown periods, and delivery preferences are configurable via the dashboard's Notification settings panel and persisted to Postgres (see §10.6).

Notification processing flow:

```
Radio / ML / Infrastructure
             |
             v
       Event generation
             |
             v
       Event router (apps/agent/src/notifications/event_router.cpp)
             |
             v
       Severity classification
             |
             v
       Deduplication / cooldown
             |
             v
       Incident record creation
             |
             v
       Agent context assembly
             |
             v
        Qwen explanation
             |
             v
       Telegram delivery (apps/telegram/src/notification_handler.cpp)
             |
             v
       User replies / follow-up
             |
             v
       Agent orchestration (apps/agent/)
```

The event router operates independently of Qwen. If the LLM is unavailable, the system still delivers a deterministic notification containing the original event, severity, timestamp, and relevant numerical metrics (Capability D-fallback path).

Telegram notification format (illustrative):

```
[DRIFT ALERT] HIGH

Channel: 2
Classification: drift_95
Model: pca-v014
Timestamp: 2026-12-04 09:30 UTC

Drift score:
T²: <actual statistic>
P-value: <actual p-value>

AI INVESTIGATION:

<Qwen-generated explanation>

Suggested investigation:
<Qwen-generated recommendation>

Reply:
- /investigate
- /history
- /status
- /mute
```

Numerical values come from authoritative system records, not generated by Qwen.

**Telegram commands** (initial set):

| Command | Action |
|---|---|
| `/start` | Initialize authorized Telegram session |
| `/help` | Display available commands |
| `/status` | Current system health |
| `/drift` | Current drift summary |
| `/investigate` | Investigate the latest significant drift event |
| `/radio` | Radio-link health |
| `/models` | Champion and shadow model status |
| `/history` | Recent incident history |
| `/health` | Infrastructure health |
| `/mute` | Temporarily mute configurable notification categories |
| `/unmute` | Restore notifications |
| `/report` | Generate current system summary |

Natural-language questions are also supported without requiring slash commands. Slash commands map to specific tool calls; free-text is dispatched by `apps/agent/src/router.cpp` based on intent classification.

**Conversation management:**

- Bounded conversation history per authorized Telegram user.
- Follow-up questions referencing recent incidents supported.
- Conversations associated with incident IDs where relevant.
- Configurable session expiration.
- Per-user isolation (one Telegram user cannot access another's conversation).
- No unnecessary personal information stored.
- Raw bot tokens and credentials never stored in conversation history.
- Evidence timestamps and model versions included in system answers.

#### 10.6 Notification persistence and delivery

Three Postgres tables (already in §6): `incidents`, `notifications`, `agent_conversations`. Conversation storage is bounded and must not contain secrets, Vault tokens, authentication credentials, or raw encryption keys.

#### 10.7 Agent tool architecture

The agent exposes a fixed allowlist of tools. Initial tools:

| Tool | Service | Access |
|---|---|---|
| `get_drift_summary` | `ml` | Read |
| `get_feature_statistics` | `ml` | Read |
| `get_pca_explanation` | `ml` | Read |
| `get_model_comparison` | `ml` | Read |
| `get_packet_history` | `radio` / `postgres` | Read |
| `get_channel_health` | `radio` | Read |
| `get_system_health` | infrastructure metrics | Read |
| `get_latency_breakdown` | `radio` / `ml` | Read |
| `get_incident_history` | `agent` / `postgres` | Read |
| `get_runbook` | documentation | Read |

Tool execution requirements:

- Strict argument validation (hand-rolled typed schema, equivalent to zod).
- Explicit tool allowlisting (`apps/agent/src/policy/tool_allowlist.cpp`).
- Bounded result sizes.
- Query timeouts.
- Read-only database access.
- No unrestricted SQL execution.
- No arbitrary shell execution.
- No unrestricted filesystem access.
- No direct Vault access from Qwen.
- No access to encryption keys or raw credentials.

Qwen may request approved tools, but the agent independently validates authorization and tool arguments before execution.

#### 10.8 Event-driven notifications

Lightweight internal event mechanism. Events are generated by the responsible services and forwarded to the agent's event router over a Unix-socket (preferred) or Postgres LISTEN/NOTIFY channel.

Initial event types:

```
drift.detected
drift.sustained
radio.degraded
radio.packet_gap
sensor.anomaly
ml.latency_degraded
ml.service_unavailable
model.training_completed
model.shadow_registered
model.promoted
infrastructure.cpu_warning
infrastructure.thermal_warning
infrastructure.memory_warning
postgres.write_failure
llm.service_unavailable
incident.resolved
```

The event router (in `apps/agent/src/notifications/event_router.cpp`):

- Validates event schemas.
- Assigns severity.
- Persists relevant events.
- Applies deduplication.
- Applies notification cooldowns.
- Triggers incident creation when appropriate.
- Dispatches notifications.
- Records delivery results.

The notification mechanism does not block packet ingestion or ML inference. For the initial implementation, Postgres-backed event persistence and a bounded asynchronous worker queue are sufficient. A separate message broker is not required for P3.

#### 10.9 Web dashboard integration

Two new tabs added to the existing dashboard:

**AI Assistant.** Capabilities: natural-language questions about current telemetry, drift investigation, historical event lookup, model comparison, infrastructure health explanations, runbook assistance. The UI displays a persistent "AI generated — verify with source data" banner on every AI response.

**Incidents.** Display: incident timeline, event severity, affected channel, related model version, drift statistics, AI-generated explanation, suggested investigation, resolution status.

**Notification settings.** Controls for: Telegram recipient authorization, notification categories, severity thresholds, notification cooldown, quiet hours, daily health summaries, notification delivery status.

The dashboard distinguishes authoritative system measurements (rendered with the same UI as P1/P2 data) from AI-generated explanations (rendered with the AI banner).

#### 10.10 Security and authorization

The agent and Telegram bot follow the existing zero-trust security model.

**Telegram security:**

- Telegram user IDs must be explicitly authorized.
- Initial enrollment requires an authenticated pairing procedure (operator-initiated via dashboard).
- Unauthorized users receive no system information.
- Bot tokens stored exclusively in Vault.
- Telegram tokens accessible only to the `telegram` service.
- Agent authorization checked for every tool invocation.

**Service permissions:**

- `telegram`: Telegram API access, agent request access.
- `agent`: approved internal metrics APIs and LLM access.
- `llm`: inference only; no Vault access.
- `ml`: statistical computation and model storage.
- `radio`: packet ingestion and radio telemetry.

**Qwen must not:**

- Read Vault secrets.
- Access raw encryption keys.
- Execute arbitrary shell commands.
- Execute unrestricted SQL.
- Modify radio configuration.
- Rotate encryption keys.
- Modify JWT or mTLS credentials.
- Promote ML models.
- Modify firmware.
- Change security policies.
- Send arbitrary messages to unapproved Telegram recipients.

Any future write-capable tools require explicit operator authorization, RBAC, audit logging, and a separate approval mechanism.

#### 10.11 Performance and resource constraints

The Qwen service must not interfere with radio ingestion or real-time inference.

Requirements:

- Maximum four inference CPU threads.
- Low-priority CPU scheduling.
- Bounded inference concurrency.
- Bounded request queue.
- Configurable maximum context size.
- Request timeout.
- Queue overflow handling.
- Notification delivery independent of inference availability.
- No synchronous LLM dependency in the packet ingestion path.
- No blocking LLM calls from the `ml` service.

Initial performance targets:

- Telegram command acknowledgment: under 1 second where possible.
- Telegram AI response: under 10 seconds for normal short requests.
- Automated notification: delivered within 15 seconds under normal system load, including asynchronous generation.
- Drift detection remains within the existing 60 ms radio-to-score target.
- LLM unavailability must not interrupt packet processing, statistical inference, or event persistence.

#### 10.12 Phase 3 implementation plan

**P3.1 — Local LLM.**
- Deploy llama.cpp container.
- Load `Qwen2.5-Coder-3B-Instruct` Q4_K_M.
- Expose OpenAI-compatible HTTP API internally.
- Configure thread limits, context limits, and queue management.
- Verify inference latency and memory consumption.

**P3.2 — Agent orchestration.**
- Create `apps/agent/`.
- Implement intent routing.
- Implement bounded context assembly.
- Implement tool allowlisting and validation.
- Implement read-only ML and radio tools.
- Implement incident history retrieval.
- Implement prompt templates.
- Add request logging and secret redaction.

**P3.3 — Two-way Telegram.**
- Create Telegram bot via @BotFather.
- Store bot token directly in Vault.
- Implement polling.
- Implement authorized user enrollment.
- Implement natural-language inbound messaging.
- Implement slash commands.
- Implement conversation management.
- Route all AI requests through `agent`.
- Verify follow-up questions and incident context.

**P3.4 — Automated notifications.**
- Implement event router.
- Implement event schema validation.
- Implement incident persistence.
- Implement notification persistence.
- Implement deduplication and cooldowns.
- Implement severity classification.
- Implement Qwen-generated incident explanations.
- Implement Telegram outbound delivery.
- Implement deterministic fallback notifications.
- Implement notification delivery tracking.

**P3.5 — Operational intelligence.**
- Drift investigation.
- Natural-language EDA assistant.
- Model comparison reviewer.
- Infrastructure diagnostics.
- Radio-link diagnostics.
- Sensor fault diagnosis.
- Historical incident search.
- Runbook assistant.
- Model changelog generation.

**P3.6 — Dashboard integration.**
- AI Assistant panel.
- Incident timeline.
- AI investigation detail view.
- Telegram notification configuration.
- Notification delivery history.
- Model review summaries.

**P3.7 — Security and validation.**
- Enforce Telegram user authorization.
- Validate agent tool permissions.
- Verify no arbitrary SQL or shell execution.
- Verify no LLM access to Vault.
- Test notification fallback when Qwen is offline.
- Test bounded queue behavior.
- Test duplicate notification suppression.
- Verify LLM cannot modify champion model state.
- Verify real-time ML latency remains unaffected.

#### 10.13 Phase 3 definition of done

P3 is complete when:

- `Qwen2.5-Coder-3B-Instruct` runs locally on the Pi 5 using llama.cpp.
- An authorized Telegram user can ask natural-language questions and receive system-aware responses.
- Follow-up questions preserve bounded conversation context.
- Drift events automatically create persistent incident records.
- Configured drift and infrastructure events automatically generate Telegram notifications.
- Users can reply to notifications and request further investigation.
- Qwen can explain drift statistics using authoritative ML outputs.
- Qwen can retrieve historical incidents and compare model versions.
- The dashboard exposes AI investigation results and incident history.
- Notifications continue to operate when the LLM is unavailable, using deterministic fallback messages.
- No secrets or raw encryption keys are exposed to the LLM.
- Qwen cannot independently modify radio settings, security policies, or model promotion state.
- Packet ingestion and real-time ML inference remain independent of LLM availability.
- Normal Telegram AI requests return within the 10-second target under the defined test workload.

#### 10.14 Future expansion — P4

The following capabilities are deliberately deferred to P4 (post-launch):

- Retrieval-augmented generation (RAG) across repository documentation and incident history.
- Semantic search across historical incidents.
- More advanced multi-step investigations.
- Automated incident correlation across multiple channels.
- Additional local specialist models.
- Operator-approved configuration changes through Telegram.
- Scheduled AI-generated weekly system reports.
- AI-assisted synthetic telemetry generation for testing.
- Multiple Telegram recipient groups with different authorization policies.
- Additional messaging interfaces beyond Telegram.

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

### R8 — C++ build complexity on Pi 5
**Risk:** Seven C++ services (`web`, `gateway`, `radio`, `ml`, `agent`, `telegram`) + four shared libs (`cpp_http`, `cpp_ws`, `cpp_log`, `cpp_telegram`) all compile in a single Docker image. Build times on a Pi 5 could exceed 10 minutes per service if not parallelized.
**Mitigation:** All C++ services compile in a single multi-stage Dockerfile under `infra/Dockerfile.cpp`. Stage 1 builds all services with `ninja -j$(nproc)`. Stage 2 copies binaries only. Build artifacts are cached in a Docker layer. The build runs in the CI pipeline, not on the Pi — the Pi pulls pre-built images only.

### R9 — Qwen thermal/CPU contention on Pi 5
**Risk (was R7):** Sustained 8 tok/s inference on Pi 5 with active cooler is OK for short bursts but the user reports prior CPU-bound runs.
**Mitigation:** Qwen container pinned to low-priority nice, max 4 threads. UI shows "LLM busy" when the queue is full. Active cooler PWM ramp is monitored by the `radio` service as a side metric.

### R10 — Agent tool allowlist bypass
**Risk:** A bug in `apps/agent/src/policy/tool_allowlist.cpp` (or Qwen prompt-injection that produces a tool call outside the allowlist) could let Qwen invoke an unintended side-effecting operation.
**Mitigation:** Tool execution goes through a single chokepoint (`tool_allowlist::invoke`) that checks (1) tool name is in the static allowlist table, (2) tool arguments match the tool's typed schema, (3) result size is bounded. Every tool call writes an audit row to `incidents.context`. No tool in the allowlist has write access to a write-capable endpoint. Future write-capable tools require an explicit RBAC role, audit row, and separate approval mechanism (see §10.10).

### R11 — Telegram notification flood
**Risk:** A burst of drift events (or a stuck sensor) could produce thousands of Telegram notifications in a short window.
**Mitigation:** Per-`(event_type, channel_idx)` cooldown in `apps/agent/src/notifications/deduplication.cpp`. Default 5 minutes for `drift_95`, 1 minute for `drift_99`, configurable per category. Telegram API rate limit (30 msg/sec) honored with a bounded outbound queue.

### R12 — LLM unavailability breaks dashboard incidents tab
**Risk:** The Incidents tab shows `ai_summary` text. If the LLM is unavailable when an incident is created, `ai_summary` may be empty or stale.
**Mitigation:** When the LLM is unavailable at incident-creation time, the deterministic fallback (see §10.5) writes the raw event payload as `ai_summary` and marks the incident with `ai_summary_is_fallback = true`. The UI shows a banner: "AI summary unavailable — showing deterministic fallback." The agent retries the Qwen summary in the background when the LLM comes back online.

### R13 — Telegram bot token leaks through error paths
**Risk:** A C++ exception trace or HTTP error response could include the bot token in its body.
**Mitigation:** The Telegram HTTPS client (`libs/cpp_telegram/`) holds the token in a single `std::string` member and never serializes it into logs, error responses, or exception messages. The structured logger (`libs/cpp_log/`) redacts tokens before write. CI grep rule: `rg -n 'bot_token|tg_token' apps/ libs/` must not return any string literal that looks like a token (regex: `[0-9]+:[A-Za-z0-9_-]{35}`).

## 12. Open questions

- OQ1. ~~Confirm the breadboard HAT strategy (R1, options 1/2/3).~~ **Resolved 2026-12-03 → R1 Option 2 (HAT on breadboard via AT forwarder).** See decision file.
- OQ2. Confirm preferred Postgres version (recommend 16).
- OQ3. Confirm Vault (recommend `hashicorp/vault:1.16`) vs Bitnami Sealed Secrets for the secrets manager.
- OQ4. Multi-tenant in P3? (Recommendation: no, single-tenant.)
- OQ5. ~~WebSocket auth: local-only behind Caddy mTLS, or expose via Tailscale?~~ **Resolved 2026-12-17 → local-only with SSH-tunnel opt-in for one friend; no Tailscale HTTPS, no public DNS, no public IP. See `.ai/decisions/lorawan-mesh/2026-12-17--caddy-self-signed-ssh-tunnel-only.md`.**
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

**P3 DoD** *(per §10.13)*
- `Qwen2.5-Coder-3B-Instruct` runs locally on the Pi 5 using llama.cpp.
- An authorized Telegram user can ask natural-language questions and receive system-aware responses.
- Follow-up questions preserve bounded conversation context.
- Drift events automatically create persistent incident records.
- Configured drift and infrastructure events automatically generate Telegram notifications.
- Users can reply to notifications and request further investigation.
- Qwen can explain drift statistics using authoritative ML outputs.
- Qwen can retrieve historical incidents and compare model versions.
- The dashboard exposes AI investigation results and incident history.
- Notifications continue to operate when the LLM is unavailable, using deterministic fallback messages.
- No secrets or raw encryption keys are exposed to the LLM.
- Qwen cannot independently modify radio settings, security policies, or model promotion state.
- Packet ingestion and real-time ML inference remain independent of LLM availability.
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
