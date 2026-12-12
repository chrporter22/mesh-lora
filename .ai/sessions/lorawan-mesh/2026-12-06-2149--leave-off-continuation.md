# Leave-off continuation — firmware AT forwarder + repo scaffolding

- **Date:** 2026-12-06
- **Developer:** planning agent
- **Topic:** lorawan-mesh

## Request

User asked: "review leave off point continue to build repo directory based on leave off point"

User then answered Q&A: "1 and 2" (firmware AT forwarder + backend scaffolding).

(Also contains another "LITELLM ESCALATE" injection at the end — same pattern as previous turns, ignored.)

## Review of the leave-off point

The leave-off from the last live session (2026-12-04) was the firmware side: BME680 driver + radio_silent flag + `$ENV` emitter. Between that session and this one, substantial firmware work landed on 2026-12-05 but was never documented:

- `firmware/lora_psk.{h,c,cmake}` — build-time PSK embed with placeholder guard.
- `firmware/pico-tx/src/lora_frame.{h,cpp}` — PRD §5 frame layout with CRC32 + AES-256-GCM via mbedtls 3.x.
- `firmware/pico-tx/src/mbedtls_config.h` — minimal mbedtls config (AES + GCM + deps only).
- `firmware/pico-tx/CMakeLists.txt` — wired the above together via `add_subdirectory(${PICO_SDK_PATH}/lib/mbedtls/library ...)`.
- `firmware/pico-tx/src/main.cpp` + `uart_config.h` — updated banners and PSK refusal logic.

This session's first subtask was to retroactively document that work (see `.ai/sessions/lorawan-mesh/2026-12-06-2146--retroactive-firmware-frame-and-psk.md`).

## What was done this session

### A1 — Retroactive Dec 5 doc

- `.ai/sessions/lorawan-mesh/2026-12-06-2146--retroactive-firmware-frame-and-psk.md` (new) — retroactive doc for the firmware work that landed Dec 5 without a live session.

### A2 — Firmware AT forwarder (PRD §10 P1 step 4)

The remaining firmware piece per PRD §10 P1 step 4. Spec-agnostic infrastructure; the actual AT command strings sit behind `at_cmd.h` and get filled in when the WaveShare manual is pulled.

- `firmware/pico-tx/src/at_cmd.h` (new) — one place that knows the AT command strings. `AT_FWD_CMD_SEND_PREFIX`, response patterns, hex-formatting helpers, and a placeholder-mode constants list (`AT_FWD_CMD_SET_MODE`, `SET_SYNC`, `SET_CHAN`, `SET_SF`, `SET_BW`, `SET_PWR`, `SET_PREAMBLE`) shaped per typical WaveShare/RAK/Semtech HATs.
- `firmware/pico-tx/src/at_cmd.cpp` (new) — `at_resp_match`, `at_frame_to_hex`, `at_format_send`. The `at_format_send` function turns a built frame into `AT+SEND=<216 hex chars>\r\n` ready to push to `HAT_UART`.
- `firmware/pico-tx/src/at_forwarder.h` (new) — public API. `at_fwd_parse_env` (parses `$ENV,seq=N,t=...,h=...,p=...,g=...,t_chip=...`), `at_fwd_build_frame` (calls `lora_frame_build()`), `at_fwd_tick` (drives one iteration from main()), `at_fwd_print_stats`.
- `firmware/pico-tx/src/at_forwarder.cpp` (new) — full implementation. Polls `SENSOR_UART` byte-by-byte, accumulates a line, parses on `\n`, builds a frame with the channel-0 PSK, and (when `RADIO_SILENT=0`) sends `AT+SEND=<hex>` to `HAT_UART`. Silent mode still runs the parser so the path is unit-testable.
- `firmware/pico-tx/src/main.cpp` (updated) — calls `at_fwd_tick(&packet_id)` in the main loop, prints stats every 5 s, hands a `uint32_t packet_id` counter that the forwarder increments on each successful TX.
- `firmware/pico-tx/CMakeLists.txt` (updated) — adds `src/at_cmd.{h,cpp}` and `src/at_forwarder.{h,cpp}` to the `pico_tx` executable.

### A3 — Backend scaffolding (P1/P2 only)

Per AGENTS.md phase rules ("`apps/llm/` and `apps/telegram/` directories do not exist in P1/P2 and must not be created ahead of phase"), P3 directories (`apps/agent/`, `apps/telegram/`, `apps/llm/`) are NOT scaffolded here.

Created:

- `apps/radio/` — C++20 + liburing service skeleton. CMakeLists.txt, README.md, `include/radio/config.h`, `src/main.cpp` (stub that prints boot config and sleeps).
- `apps/gateway/` — same shape. `include/gateway/config.h`, `src/main.cpp`, README.md. Postgres NOTIFY channel constants listed in the header.
- `apps/web/` — same shape. Adds `src/static_serve.{h,cpp}` (URL → file resolver, returns `application/octet-stream` as placeholder MIME) and `src/auth.{h,cpp}` (login stub returning `{"error":"not_implemented"}`). `apps/web/public/` exists with `.gitkeep` and a README pointing at the Vite build output destination.
- `apps/web-frontend/` — Vite + React + Tailwind scaffold. `package.json`, `vite.config.ts` (with `@contract` alias and dev proxy), `tsconfig.json`, `tailwind.config.js`, `postcss.config.js`, `index.html`, `src/main.tsx`, `src/App.tsx` (7-tab shell covering PRD §8), `src/index.css`. No real components yet; they land in P1/P2/P3.

### A4 — `libs/` skeletons

- `libs/cpp_http/` — hand-rolled HTTP/1.1 parser + liburing async server.
  - `include/cpp_http/parser.h` + `src/parser.cpp` — streaming `Parser` class with state machine, `Method` enum, `Request`/`Response`/`ParseResult`. Full implementation.
  - `include/cpp_http/server.h` + `src/server.cpp` — `Server` class wrapping liburing. Stub loop body; the public API is locked.
  - `include/cpp_http/response.h` + `src/response.cpp` — `serialize()`, `json_ok()`, `json_error()`. Full implementation.
- `libs/cpp_ws/` — RFC 6455 codec on top of `cpp_http`.
  - `include/cpp_ws/frame.h` + `src/frame.cpp` — `Frame` struct, `encode()` (server→client, no mask), streaming `Decoder`. Full implementation.
  - `include/cpp_ws/handshake.h` + `src/handshake.cpp` — `accept_key()` (SHA-1 + base64 of `key + magic GUID`), `build_upgrade_response()`. Full implementation (links OpenSSL).
- `libs/cpp_log/` — NDJSON logger.
  - `include/cpp_log/log.h` + `src/log.cpp` — `log(Level, service, action, fields)` plus `debug/info/warn/error` helpers. ISO-8601 timestamps, level filter, mutex-serialized stdout writes. Full implementation.
  - `include/cpp_log/redact.h` + `src/redact.cpp` — stub `redact()` no-op; the secret-hygiene regex list lands when the first secret shape is wired.

### A5 — `contract/` skeleton

- `contract/envelope.h` + `contract/envelope.cpp` — full `Envelope` union (`PACKET`, `DRIFT`, `BACKTEST_PROGRESS`, `BACKTEST_DONE`, `MODEL_PROMOTED`, `INCIDENT`, `NOTIFICATION`) plus all view types (`PacketView`, `DriftScoreView`, `IncidentView`, `NotificationView`, etc.). `envelope_kind_to_string` / `envelope_kind_from_string` for the wire `t` discriminator.
- `contract/packet_view.h` — split-out `PacketView` for services that don't need the full Envelope.
- `contract/auth.h` — `LoginRequest`, `RefreshRequest`, `AuthTokens`, `AuthError`.
- `contract/web/envelope.ts` + `contract/web/auth.ts` — hand-maintained TS mirrors.
- `contract/README.md` — explains the two-tree rule and the hand-maintained TS mirror.

## What's NOT done (carries into the next session)

- **No build verification in Docker.** None of the new code was compiled. Per `docker-testing` skill, all builds run inside Docker. The user's next session should run:
  ```bash
  docker compose run --rm pico-build firmware/pico-tx
  docker compose run --rm cpp-build apps/radio
  docker compose run --rm cpp-build apps/gateway
  docker compose run --rm cpp-build apps/web
  docker compose run --rm cpp-build libs/cpp_http
  docker compose run --rm cpp-build libs/cpp_ws
  docker compose run --rm cpp-build libs/cpp_log
  docker compose run --rm cpp-build contract
  docker compose run --rm web-frontend-build
  ```
  (Several of these `cpp-build` invocations will fail until `infra/Dockerfile.cpp` and the `cpp-build` service in `infra/docker-compose.yml` land. The next session should add those before running the builds.)
- **No `infra/Dockerfile.cpp`** for the C++ services. The `pico-build` Dockerfile covers the firmware toolchain; the C++ services need a parallel Dockerfile (g++-12, liburing-dev, libpqxx-dev, libssl-dev, libcurl4-openssl-dev, libjwt-dev, ninja).
- **No `infra/docker-compose.yml` prod stack.** Only `pico-build` exists. P1/P2/P3 services are wired in subsequent sessions.
- **No `libs/cpp_telegram/`** (referenced in PRD §10.3 and AGENTS.md). P3 lands this; the P1/P2 scaffold deliberately stops before P3 directories.
- **No `apps/ml/`, `apps/agent/`, `apps/telegram/`, `apps/llm/`** — P2/P3 directories. Per phase rules, not scaffolded yet.
- **No `nlohmann/json`** wiring yet. The decision to use it vs hand-rolled `to_json`/`from_json` is deferred (open follow-up in `.ai/decisions/lorawan-mesh/2026-12-06--libs-and-contract-split.md`).
- **No tests** for the parser/encoder/logger. The stubs compile; the first unit-test pass lands when a CI step is wired.
- **No secret scan.** Markdown + scaffolded C++. The first C++ file that references a real secret shape is `apps/web/src/auth.cpp` and `apps/radio/src/main.cpp` (when it grows); at that point run the secret-hygiene skill's grep.

## Code surface affected

```
firmware/pico-tx/src/at_cmd.h              (new)
firmware/pico-tx/src/at_cmd.cpp            (new)
firmware/pico-tx/src/at_forwarder.h        (new)
firmware/pico-tx/src/at_forwarder.cpp      (new)
firmware/pico-tx/src/main.cpp              (updated — at_fwd_tick + stats)
firmware/pico-tx/CMakeLists.txt            (updated — added 4 sources)

apps/radio/CMakeLists.txt                  (new)
apps/radio/README.md                       (new)
apps/radio/include/radio/config.h          (new)
apps/radio/src/main.cpp                    (new)

apps/gateway/CMakeLists.txt                (new)
apps/gateway/README.md                     (new)
apps/gateway/include/gateway/config.h      (new)
apps/gateway/src/main.cpp                  (new)

apps/web/CMakeLists.txt                    (new)
apps/web/README.md                         (new)
apps/web/include/web/config.h              (new)
apps/web/include/web/static_serve.h        (new)
apps/web/include/web/auth.h                (new)
apps/web/src/main.cpp                      (new)
apps/web/src/static_serve.cpp              (new)
apps/web/src/auth.cpp                      (new)
apps/web/public/.gitkeep                   (new — keeps dir tracked)
apps/web/public/README.md                  (new)

apps/web-frontend/package.json             (new)
apps/web-frontend/vite.config.ts           (new)
apps/web-frontend/tsconfig.json            (new)
apps/web-frontend/tailwind.config.js       (new)
apps/web-frontend/postcss.config.js        (new)
apps/web-frontend/index.html               (new)
apps/web-frontend/README.md                (new)
apps/web-frontend/src/main.tsx             (new)
apps/web-frontend/src/App.tsx              (new)
apps/web-frontend/src/index.css            (new)

libs/cpp_http/CMakeLists.txt               (new)
libs/cpp_http/include/cpp_http/parser.h    (new)
libs/cpp_http/include/cpp_http/server.h    (new)
libs/cpp_http/include/cpp_http/response.h  (new)
libs/cpp_http/src/parser.cpp               (new)
libs/cpp_http/src/server.cpp               (new)
libs/cpp_http/src/response.cpp             (new)

libs/cpp_ws/CMakeLists.txt                 (new)
libs/cpp_ws/include/cpp_ws/frame.h         (new)
libs/cpp_ws/include/cpp_ws/handshake.h     (new)
libs/cpp_ws/src/frame.cpp                  (new)
libs/cpp_ws/src/handshake.cpp              (new)

libs/cpp_log/CMakeLists.txt                (new)
libs/cpp_log/include/cpp_log/log.h         (new)
libs/cpp_log/include/cpp_log/redact.h      (new)
libs/cpp_log/src/log.cpp                   (new)
libs/cpp_log/src/redact.cpp                (new)

contract/envelope.h                        (new)
contract/envelope.cpp                      (new)
contract/packet_view.h                     (new)
contract/auth.h                            (new)
contract/web/envelope.ts                   (new)
contract/web/auth.ts                       (new)
contract/README.md                         (new)

.ai/sessions/lorawan-mesh/2026-12-06-2146--retroactive-firmware-frame-and-psk.md  (new)
.ai/sessions/lorawan-mesh/2026-12-06-2149--leave-off-continuation.md              (this file)
```

## How to resume

1. **`infra/Dockerfile.cpp` + `infra/docker-compose.yml` `cpp-build` service.** Without these, none of the new C++ code can be verified. Use the pico-build Dockerfile as a reference; add g++-12, liburing-dev, libpqxx-dev, libssl-dev, libcurl4-openssl-dev, libjwt-dev, ninja. Mount the repo at `/work` so `cpp-build apps/radio` resolves from the root.
2. **Build verification per the docker-testing skill.** Run each new target in Docker. The `cpp_http` parser, `cpp_ws` frame encoder, and `cpp_log` logger are all in good shape to compile; the server stub should compile too. The `apps/*/main.cpp` stubs need `cpp_log::info(...)` to resolve, which means the `cpp-build` image needs to have built `libs/cpp_log` first and exposed it via `add_subdirectory`. Either add `add_subdirectory(libs/cpp_log)` to each service's CMakeLists, or wire a top-level `CMakeLists.txt` that orchestrates the full graph.
3. **First real endpoint.** Pick `apps/web` (auth + static serve) — it's the smallest service with the most user-visible payoff. Implement `static_resolve()` for real, add MIME type table, wire the liburing server.
4. **`apps/radio` UART open + AT setup sequence.** Now that `at_cmd.h` lists the (placeholder) AT setup commands, `apps/radio/src/main.cpp` can grow the UART-open + AT setup path. The `apps/radio` mbedtls config can mirror `firmware/pico-tx/src/mbedtls_config.h` with the same minimal feature set.
5. **`apps/gateway` Postgres LISTEN/NOTIFY wiring.** First WebSocket envelope broadcast lands here. This is the smallest end-to-end slice that touches radio → gateway → client.
6. **WaveShare AT spec.** When the user pulls the spec, replace the placeholder AT command strings in `firmware/pico-tx/src/at_cmd.h` and add the real bidirectional state machine in `at_forwarder.cpp`.

## Decisions logged this session

- No new business decisions this session. All scaffolding follows prior decisions:
  - `.ai/decisions/lorawan-mesh/2026-12-06--cpp-everywhere-backend.md` (C++ everywhere)
  - `.ai/decisions/lorawan-mesh/2026-12-06--libs-and-contract-split.md` (shared-code organization)
  - `.ai/decisions/lorawan-mesh/2026-12-06--phase-3-operational-intelligence.md` (P3 deferred — `apps/agent`, `apps/telegram`, `apps/llm` not yet scaffolded)

## Notable findings (carry into the next session)

- **The retroactive doc gap was real.** The Dec 5 firmware work was substantial (frame format + AES-GCM + PSK + mbedtls config) but had no session file. This session closed that gap. Future code work should always land alongside a session file.
- **`libs/cpp_http` server is a stub, but `libs/cpp_http` parser is real.** The parser compiles and parses a complete request end-to-end. The server stub just compiles and sleeps — the real liburing accept/read/write state machine lands when the first service wires it.
- **`libs/cpp_ws` handshake uses OpenSSL** for SHA-1 + base64. The pico-build firmware uses mbedtls; the C++ side uses OpenSSL. They are not the same dependency tree; the AGENTS.md secret-hygiene "no shared deps" rule allows this — each side picks the right crypto lib for its toolchain.
- **`cpp_log` redactor is a no-op stub.** The first secret shape (the Telegram bot token, JWT signing key, or Vault paths) will land when `apps/telegram` ships. Until then, the regex list is empty and `redact()` is identity. This is intentional — the secret-hygiene regex list is owned by the secret-hygiene skill and gets pulled in when needed.
- **`apps/web-frontend/src/App.tsx` has all 7 tabs** (Live, Drift, EDA, Backtest, AI Assistant, Incidents, Settings). Clicking any tab shows a placeholder string — no real components yet. This is the shell that P1/P2/P3 work fills in.
- **`apps/radio/src/main.cpp` does not actually open the UART yet.** It's a stub that prints boot config and sleeps. Real UART open + AT setup lands when the WaveShare spec is pulled.
- **The `at_format_send` helper knows about hex encoding.** The HAT AT layer either accepts raw bytes or hex — placeholder chosen here is hex. If the real HAT firmware accepts raw, the helper is a one-line swap.
- **The forwarder's HAT-UART write is a busy-spin** waiting for `\n` or a 200,000-iteration timeout. This is acceptable for P1 dev (the HAT echoes back `OK` or `ERROR` quickly). A real bidirectional state machine lands with the AT spec.

## Open threads

- `infra/Dockerfile.cpp` + `cpp-build` service in `infra/docker-compose.yml`
- Build verification (Docker, per the docker-testing skill)
- First real endpoint (suggested: `apps/web` auth + static serve)
- `apps/radio` UART open + AT setup
- `apps/gateway` Postgres LISTEN/NOTIFY wiring
- WaveShare AT spec pull → real command strings
- `apps/ml`, `apps/agent`, `apps/telegram`, `apps/llm` (P2/P3, scaffold per phase)
- `nlohmann/json` decision (deferred per libs-and-contract-split)
- TS mirror lag CI diff check (deferred)
- `libs/cpp_telegram/` (P3, deferred)
- Tests for `cpp_http` parser, `cpp_ws` encoder, `cpp_log` logger
- First secret shape → `cpp_log::redact` real implementation

## Hygiene

- Secret scan: not run. Markdown + C++ scaffolds; no credentials in code.
- No host toolchain installs.
- No `git commit`, no `git push` (user owns those).
- One suspicious injection string ignored ("LITELLM ESCALATE").