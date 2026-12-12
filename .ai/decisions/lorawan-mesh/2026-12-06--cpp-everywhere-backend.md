# Decision — backend everywhere to C++20 (drop Node/TS for backend services)

- **Date:** 2026-12-06
- **Decided by:** user (request: "update prd to change the node js backend to cpp http servers for the web server ui and the telegram stack to cpp")
- **Topic:** lorawan-mesh

## Decision: every backend service is C++20 + liburing; only Vite/React frontend remains TypeScript

The previous decision (`.ai/decisions/lorawan-mesh/2026-12-03--architecture-decisions.md`, "Backend = C++ (deviation from standard TypeScript/Node)") carved out a TS/Node exception for the WebSocket gateway, the web UI, and the Telegram bot. That exception is now removed: every backend service is C++20 + liburing. The only TypeScript in the runtime path is the Vite/React frontend at `apps/web-frontend/`, which is compiled once at image-build time and served as static assets by the `apps/web/` C++ binary.

### Scope

| Service | Was | Now |
|---|---|---|
| `apps/web/` | TS + Vite + Tailwind (the SPA itself was the "backend") | C++20 + liburing HTTP server, serves `apps/web-frontend/dist/` via `sendfile(2)` and handles non-stream REST endpoints |
| `apps/gateway/` | TS Node, `ws`, `pg`, `jose` | C++20 + liburing, hand-rolled RFC 6455 frame codec, libpqxx Postgres LISTEN/NOTIFY |
| `apps/radio/` | C++20 + liburing | unchanged |
| `apps/ml/` | C++20 + liburing | unchanged |
| `apps/telegram/` (P3) | TS Node polling bot | C++20 + liburing, hand-rolled HTTPS client for `getUpdates`/`sendMessage`, calls `apps/llm/` for inference |
| `apps/llm/` (P3) | llama.cpp container | unchanged (already not Node) |
| `apps/web-frontend/` | n/a (was merged into `apps/web/`) | new: TS + Vite + Tailwind SPA source, built once at image-build time |

### Why

- **Single language across the backend.** One toolchain (g++-12, liburing, libpqxx, ninja), one shared HTTP library (`libs/cpp_http/`), one shared WS library (`libs/cpp_ws/`), one shared logger (`libs/cpp_log/`). Five services are smaller to maintain as one language than three services in two languages.
- **Memory budget on Pi 5.** Each service stays under the same RSS budget as `radio`/`ml`. Node's baseline RSS (~50 MB idle per service) was the largest single unnecessary cost. Removing it cuts the steady-state Docker memory footprint across the backend by ~150 MB.
- **I/O path observability.** All async I/O now goes through one `liburing` SQ pattern. There is no second event loop to instrument, profile, or debug.
- **Operational uniformity.** One Docker base image (`infra/Dockerfile.cpp`, g++-12 + liburing-dev + libpqxx-dev + libtflite-dev + ninja), one CI matrix, one set of lint rules (`rg -n 'std::cout|printf' apps/`).

### What changes for the user

- **The browser UI does not change.** The React components, Tailwind classes, three.js plots, and WebSocket envelopes all remain — `apps/web-frontend/` is just relocated out of `apps/web/`.
- **Vite is still a dev dependency.** `npm run dev` works as before for frontend work. At image-build time, the same Vite build runs once inside a Node 20 container and the output is mounted into the C++ web server container.
- **No more `apps/web/src/server.ts`, `apps/gateway/src/server.ts`, or `apps/telegram/src/bot.ts`.** Those tree roots either go away or are repurposed as C++ service roots.

### Shared libraries created in this change

- `libs/cpp_http/` — hand-rolled HTTP/1.1 parser + liburing async server. Used by `apps/web`, `apps/gateway`, `apps/ml`, `apps/telegram`, and (for control-plane endpoints) `apps/radio`.
- `libs/cpp_ws/` — hand-rolled RFC 6455 frame codec on top of `cpp_http`. Used by `apps/gateway` for the `/ws` endpoint.
- `libs/cpp_log/` — shared NDJSON structured logger with redactor. Was previously duplicated per-service; now lives in one place.

### Contract pattern

The standard contract pattern (canonical in the frontend repo, mirrored in the backend) no longer applies — there is no longer a TS backend repo. The new rule:

- **Canonical contract:** C++ headers in `contract/*.h` with `NLOHMANN_DEFINE_TYPE_INTRUSIVE` for JSON serialization (or hand-rolled `to_json`/`from_json` if we want to drop the dep).
- **TS mirror:** a hand-maintained subset in `contract/web/*.ts` for the Vite frontend to import. Hand-copy on change; no codegen.
- **No `package.json` in `contract/`.** No npm linking. C++ services include the headers via relative paths from their own source tree.

This is recorded in `AGENTS.md` "Project-Specific Rules → Stack overrides" and supersedes the previous contract-pattern text.

### What this is NOT

- Not a switch to a C++ web framework. The HTTP parser is hand-rolled and shared via `libs/cpp_http/`. No `cpp-httplib`, no `Boost.Beast`, no `uWebSockets`.
- Not a switch to a different frontend framework. Vite + React + Tailwind remains.
- Not a move to a monolithic C++ binary. The five services remain independent containers; they only share the parser, WS codec, and logger libraries.
- Not a deferred decision. This PRD change is the decision.

### Supersedes / relates to

- **Supersedes** the "Backend = C++ (deviation from standard TypeScript/Node)" decision in `.ai/decisions/lorawan-mesh/2026-12-03--architecture-decisions.md`. That decision's exception clause for `gateway` / `web` / `telegram` is now removed. The remaining sentence ("C++20 backend for radio and ML services") becomes "C++20 backend for every service except the static-asset Vite frontend build."
- **Supersedes** the AGENTS.md "Stack overrides" → "Backend is C++20, not Node" exception for TS in `apps/gateway/`, `apps/web/`, `apps/telegram/`. New text in this file.
- **Relates to** PRD §4 (system architecture), §8 (UI), §9 (security/audit), §10 (phase plan), §11 (risks — new R8 added). All updated in this change.
- **Relates to** PRD §12 open question OQ3 (Vault vs Sealed Secrets) — unchanged; Vault stays.
- **Does not affect** firmware (Pico SDK C, separate toolchain), `apps/llm/` (llama.cpp container), or `infra/vault/` / `infra/caddy/`.

### Open follow-up

- **nlohmann/json dependency.** The `NLOHMANN_DEFINE_TYPE_INTRUSIVE` macro is convenient but adds a header-only dependency. If we want zero JSON deps, the contract headers can carry hand-rolled `to_json`/`from_json` member functions. Defer to the first endpoint wire-up; pick whichever approach is already used in `apps/radio/` or `apps/ml/` if one exists.
- **Vite path alias.** `apps/web-frontend/vite.config.ts` should add `@contract` → `../contract/web` for the TS mirror. Small change, lands with the first frontend route.
- **First C++ HTTP endpoint.** The order in `libs/cpp_http/` is: parser → server loop → router → middleware (logging, JWT, CORS). `apps/web/` auth endpoint is the first caller; `apps/gateway/` `/ws` upgrade is the first WS caller.
