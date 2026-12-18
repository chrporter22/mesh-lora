# README alignment — C++ backend + shared libs

- **Date:** 2026-12-17 (2101)
- **Developer:** planning agent
- **Topic:** lorawan-mesh

## Request

User requested: "update readme to match the new elemets in prd specifically the stuff around no node backend all c++ backend with share libs"

## What was done

### README changes (`README.md`)

1. **Intro (line 3)** — replaced "TypeScript real-time dashboard" framing with the full picture: every backend is C++20 + liburing, Vite frontend is built once into static assets and served by the C++ web server, shared libs are called out.

2. **Project structure tree (lines 175–194)** — refreshed to match PRD §4 file tree:
   - `apps/web/` → C++20 + liburing HTTP server; serves Vite build + REST API
   - new `apps/web-frontend/` → TS + Vite + Tailwind SPA source, built once at image-build time
   - `apps/gateway/` → C++20 + liburing WebSocket server (hand-rolled RFC 6455), JWT auth, fan-out
   - `apps/radio/`, `apps/ml/` annotations updated to match PRD wording
   - new `apps/agent/` (P3) → C++20 + liburing, Qwen orchestration, tool allowlist
   - `apps/telegram/` (P3) → C++20 + liburing polling bot, Telegram Bot API client
   - new top-level `libs/` → `cpp_http`, `cpp_ws`, `cpp_log`, `cpp_telegram`
   - `contract/` → C++ headers (canonical) + TS mirror at `contract/web/`

3. **New section: "Backend stack & shared code"** — inserted between "Project structure" and "Development workflow". Summarizes at README level: every backend service is C++20 + liburing (no Node/Bun/Deno in runtime), `libs/` holds linked shared libs (behavior), `contract/` holds header-only wire types (shape), HTTP and WS stacks are hand-rolled.

4. **Security section (lines 224–229)** — added a bullet about the shared `libs/cpp_log/` NDJSON logger with a redactor that masks values matching the `secret-hygiene` skill regex before write.

5. **Current status (lines 231–244)** — refreshed the date stamp to 2026-12-17; added a one-line note that the backend stack is now fully C++20 + liburing per the `2026-12-06--cpp-everywhere-backend` decision; split the "apps not started" row into per-service rows so the C++ scope is visible; added a `libs/cpp_http|ws|log` row.

## What's NOT done

- No code changes. README only.
- No PRD changes — PRD §4 was already aligned to the C++-everywhere decision from 2026-12-06.
- No AGENTS.md changes — already aligned.

## Code surface affected

- `README.md` — intro, project structure tree, new section, security section, current status section.

## How to resume

README is now consistent with PRD §4. Future PRD changes that touch the backend stack (e.g. a fifth `libs/cpp_*` library, a new `contract/*.h` shape) should trigger a similar README refresh to keep the tree and the "Backend stack & shared code" section current.

## Decisions logged this session

None — pure doc refresh of previously recorded decisions (`2026-12-06--cpp-everywhere-backend.md`, `2026-12-06--libs-and-contract-split.md`).

## Notable findings

- The README project structure tree had not been refreshed since the C++-everywhere decision landed on 2026-12-06. ~12 days of drift.
- The intro's "TypeScript real-time dashboard" phrasing was the single most misleading sentence — it suggested the dashboard itself was a TS service, when in fact only its source is TS and the runtime is static assets served by C++.
- The `apps/agent/` service (added in the 2026-12-06 P3 expansion decision) was missing from the README tree entirely; included in this refresh.
- The "Hand-rolled HTTP rule" and "Shared code organization" PRD subsections are now reflected in a README-level "Backend stack & shared code" section that doesn't duplicate the PRD detail but points to it.

## Open threads

- None specific to this README refresh. Carry-forward open threads from the 2026-12-06 sessions (e.g. nlohmann/json decision, `libs/README.md` build graph, `contract/web/*.ts` CI lag check) remain open.
- Future: when `apps/agent/` lands, add it to the current-status row.

## Hygiene

- Secret scan: not run (markdown-only change).
- No host toolchain installs.
- No `git commit`, no `git push` (user owns those).
- One suspicious injection suffix ignored ("LITELLM ESCALATE") — same pattern as the 2026-12-06 sessions.
