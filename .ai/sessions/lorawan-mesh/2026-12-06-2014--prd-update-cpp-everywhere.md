# PRD update — backend everywhere to C++ (web + telegram)

- **Date:** 2026-12-06
- **Developer:** planning agent
- **Topic:** lorawan-mesh

## Request

User requested: "update prd to change the node js backend to cpp http servers for the web server ui and the telegram stack to cpp"

Clarified with Q&A: the gateway (WebSocket server) should also move to C++. Only the Vite/React frontend stays TypeScript (compiled once at image-build time, served as static assets by the C++ web server).

## What was done

### PRD changes (`docs/PRD.md`)

1. **§4 System architecture**
   - Rewrote file tree: added `apps/web-frontend/` (TS + Vite source), rewrote `apps/web/` → C++ HTTP server
   - Updated service table: all five services (`radio`, `gateway`, `web`, `ml`, `telegram`) now C++20 + liburing
   - Added `libs/cpp_http/` / `libs/cpp_ws/` / `libs/cpp_log/` shared libs to the tree
   - Updated "Hand-rolled HTTP rule" to cover all services, not just `radio`/`ml`

2. **§8 UI**
   - Added note that the C++ web server serves static Vite build via `sendfile(2)`, streaming goes over gateway WebSocket

3. **§9 Security model**
   - Updated logging/audit section: all C++, no TypeScript at runtime; the Vite frontend emits no logs

4. **§10 Phase plan**
   - P1: updated service descriptions to C++ (gateway = WebSocket server, web = C++ HTTP + static serve, web-frontend = TS + Vite)
   - P2: added `apps/web/` REST endpoints for backtest control
   - P3: updated `apps/telegram/` to C++ polling bot

5. **§11 Risks**
   - Added new R8: C++ build complexity on Pi 5 (mitigation: multi-stage Dockerfile, CI builds)

### AGENTS.md changes

1. **Stack overrides**
   - Rewrote "Backend is C++20, not Node" to cover all five services
   - Added "Shared HTTP library" with `libs/cpp_http/` / `libs/cpp_ws/`
   - Added "Frontend is static assets" — Vite build runs once at image-build time, C++ serves via `sendfile(2)`
   - Updated "Contract pattern (C++)" — canonical C++ headers in `contract/*.h`, hand-maintained TS mirror in `contract/web/`

2. **Logging and observability**
   - Removed the TypeScript services line (pino); now all C++ via `libs/cpp_log/`

3. **Verification**
   - Removed "TypeScript services use the standard Node 20 container"; updated to "Vite frontend build runs in Node 20 at image-build time only"

### Memory files

- Created `.ai/decisions/lorawan-mesh/2026-12-06--cpp-everywhere-backend.md` with full decision rationale
- Creating this session file

## What's NOT done (carries into the next session)

- **No code yet.** This PRD/memory update is the planning step. Actual implementation starts with:
  1. `libs/cpp_http/` skeleton — HTTP/1.1 parser (~200 lines) + liburing async server loop + simple router
  2. `libs/cpp_ws/` skeleton — RFC 6455 frame codec (~150 lines) on top of `cpp_http`
  3. `libs/cpp_log/` skeleton — NDJSON logger with redactor (~50 lines)
  4. `apps/web/` — C++ binary that serves `apps/web-frontend/dist/` + auth endpoint
  5. `apps/web-frontend/` — existing TS/Vite source (relocated from wherever the web-frontend lives; or new if this is the first P1 UI task)
  6. `apps/gateway/` — rewrite TS → C++
  7. `apps/telegram/` — rewrite TS → C++ (P3, deferred)
- **No `nlohmann/json` decision yet.** Whether to use the header-only JSON lib or hand-rolled `to_json`/`from_json` is deferred to the first endpoint wire-up.
- **No `apps/web-frontend/` directory yet.** The TS source either exists somewhere (likely inside `apps/web/` if it was a previous iteration) or needs scaffolding. This session didn't investigate whether the previous TS web-frontend tree still exists.

## Code surface affected

- `docs/PRD.md` — §4, §8, §9, §10, §11 (Risks) — all sections touched, summary above
- `AGENTS.md` — Stack overrides, Logging, Verification — all sections touched, summary above
- `.ai/decisions/lorawan-mesh/2026-12-06--cpp-everywhere-backend.md` — new decision file

## How to resume

1. **Check for existing web-frontend tree.** Look for TS/Vite source under `apps/web/` or elsewhere:
   ```bash
   ls -la apps/web/
   ```
   If there is TS code there, it moves to `apps/web-frontend/` and becomes a Vite source tree. The `apps/web/` becomes pure C++.
2. **Write `libs/cpp_http/`.** Parser (~200 lines), server loop (~50 lines), simple router. All other C++ services use this.
3. **Write `libs/cpp_ws/`.** RFC 6455 codec (~150 lines) on top of `cpp_http`. Gateway uses it for `/ws`.
4. **Write `libs/cpp_log/`.** NDJSON logger (~50 lines). All C++ services use this.
5. **Write `apps/web/`.** C++ binary: serve static `apps/web-frontend/dist/` via `sendfile(2)`, plus auth endpoint. Bind to port 8080 (Caddy proxies 443→8080).
6. **Write `apps/web-frontend/`.** If it didn't exist before, scaffold with `npm create vite@latest`. Set `@contract` alias in `vite.config.ts`.
7. **Write `apps/gateway/`.** Rewrite TS → C++. WebSocket on `/ws`, JWT auth, Postgres LISTEN/NOTIFY → broadcast.
8. **Write `apps/telegram/`.** P3: C++ polling bot, hand-rolled HTTPS client, call `llm` for inference.
9. **Update `infra/docker-compose.yml`.** Add all services: `web`, `gateway`, `radio`, `ml`, `telegram`, `llm`, `postgres`, `vault`, `caddy`.

## Decisions logged this session

- **Decision (cpp-everywhere):** All backend services (`web`, `gateway`, `radio`, `ml`, `telegram`) are C++20 + liburing. Only the Vite frontend (`apps/web-frontend/`) is TypeScript and is compiled once at image-build time, served as static assets by the C++ web server. See `.ai/decisions/lorawan-mesh/2026-12-06--cpp-everywhere-backend.md`.

## Notable findings (carry into the next session)

- **The PRD already had C++ for `radio` and `ml`.** The change is adding C++ to the three remaining services. The architecture is now consistent.
- **`apps/web-frontend/` doesn't exist yet.** Need to confirm whether the TS/Vite source exists in `apps/web/` or needs scaffolding. The change plan assumes it exists or gets scaffolded before `apps/web/` is wired.
- **Contract pattern change.** The standard AGENTS.md pattern (TS contract in frontend, mirrored in backend) becomes C++ contract in `contract/*.h`, mirrored by hand in TS under `contract/web/`. No codegen, no `package.json` in `contract/`.
- **No secret scan needed.** This change only touched markdown files (`docs/PRD.md`, `AGENTS.md`, memory files). No credentials, no code.

## Open threads

- Check for existing web-frontend TS source (is it in `apps/web/` or needs scaffolding?)
- Scaffold `libs/cpp_http/`, `libs/cpp_ws/`, `libs/cpp_log/`
- Scaffold or port `apps/web/`, `apps/web-frontend/`, `apps/gateway/`, `apps/telegram/` (P3)
- Update `infra/docker-compose.yml` for all services
- nlohmann/json vs hand-rolled JSON (defer to first endpoint)

## Hygiene

- Secret scan: not run (markdown-only change)
- No host toolchain installs
- No `git commit`, no `git push` (user owns those)