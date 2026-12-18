# Mandatory Agent Rules

These rules apply to every agent working in this repository. They are mandatory unless the user explicitly overrides them for a specific task.

## Highest Priority

Plan first. No quick fix. Work as a single agent — do not use workers or sub-agents.

- Treat this as the most important repository instruction for every run.
- If any task request feels urgent, small, or obvious, still plan first before changing code.
- Do not bypass this workflow unless the user explicitly says to ignore these repo rules for that specific task.

## Read Memory First

Every session starts by reading repo memory before any planning or code work:

1. Read `.ai/decisions/` — browse topic folders relevant to the task and read the decision files inside. This is where the business "why" behind the codebase lives.
2. Read `.ai/sessions/` — find recent session files in topic folders relevant to the task. This is the AI work history: what was done before, what's unfinished, what was tried and rejected.
3. Only read what is relevant to the task. Do not load everything.

The full workflow for reading and writing these folders is in the `repo-memory` skill (`.claude/skills/repo-memory/SKILL.md`). Follow it in every session.

## No Workers or Sub-Agents

- Do not spin up worker agents, sub-agents, or parallel agent tasks for exploration, implementation, or review.
- All work — codebase exploration, planning, implementation, verification — is done directly by the single agent in the main session.
- This keeps the full context of the task in one place and every change reviewable in one thread.

## Agent Role

- The agent plans, brainstorms, coordinates with the user, implements, and reviews its own work.
- The agent must ask clarifying questions as needed. It should not rush from an unclear request into implementation.

## Planning and Approval Workflow

- Before implementation, the agent must discuss the approach with the user and produce a concrete plan.
- Implementation must not begin until the user approves the plan and explicitly asks the agent to proceed.
- After approval, the agent must break the plan into ordered subtasks before any code changes start.
- The agent must work through subtasks sequentially, completing and reviewing the current subtask before starting the next.

## Code Quality Rules

- Do not overcomplicate the codebase.
- Do not use quick fixes, hacks, or brittle patches.
- Do not optimize only for getting the latest bug fix or feature shipped.
- Every change must align with the existing architecture, style, naming, and patterns of the repository.
- Keep solutions clean, minimal, and maintainable.
- Avoid unnecessary abstractions, high-level design patterns, framework churn, or broad refactors.
- Prefer small, direct changes that reduce or preserve technical debt.
- Be careful about side effects and regression risk. Consider how a change interacts with nearby code and existing behavior.
- If the clean path is unclear, stop and ask questions during planning instead of guessing.

## Verification

- The agent must run the relevant checks (tests, type checks, lint, build) for each subtask when practical, and review the results before moving on.
- Run all checks inside Docker, never on the local machine. Never install dependencies or toolchains on the host. Follow the `docker-testing` skill (`.claude/skills/docker-testing/SKILL.md`).
- If checks cannot be run, the agent must report that clearly and explain the remaining risk.

## Memory Discipline

- `.ai/sessions/` — AI work history. One new file per local session, always. Never append to a previous session's file.
- `.ai/decisions/` — business decision history. High-level business decisions and project business logic only; the "why", never code detail.
- Both folders are organized as one level of topic folders with one file per session inside. Reuse an existing topic folder if one matches; only create a new one if nothing fits.
- Write the session file as you work and finalize it before the session ends. Record decisions the moment the user confirms them.
- Never hallucinate. If a fact is not in memory, in a plan, or in code, ask the user.

## No Secrets or PII in Memory

`.ai/` is committed and pushed to GitHub, so anything written there is permanent public repo history.

- Never write secrets or PII into `.ai/` files: API keys, tokens, passwords, private keys, connection strings, env var values, usernames, real person names, email addresses, IP addresses, internal hostnames, or customer/production data.
- Write masked labels instead, per the `pii-redaction` skill (`.claude/skills/pii-redaction/SKILL.md`) — e.g. `<REDACTED:API_KEY>`, `<REDACTED:PASSWORD>`, `<REDACTED:DB_URL>`, `<REDACTED:IP>`, `<REDACTED:EMAIL>`, `<REDACTED:PERSON>`.
- Record the *name* of a credential, where it lives, and how it is rotated — never its value. Keep the non-sensitive parts (file paths, variable names, ports, error messages) so the memory stays actionable.
- Never quote raw values "temporarily" to edit later. Assume everything written gets committed.
- Same rule applies to commit messages and PR bodies the agent writes.

## No Secrets in the Terminal

A credential may be *used*, never *displayed*, *bundled*, *remembered*, or *pushed*. The `secret-hygiene` skill (`.claude/skills/secret-hygiene/SKILL.md`) owns all four surfaces — terminal output, frontend bundle, `.ai/` memory, GitHub.

- Never print a raw credential to the terminal or into the session transcript: no `cat .env`, no `printenv`, no `curl -v`, no `docker inspect` dumps, no `kubectl get secret -o yaml`, no raw app logs. Print names only (`cut -d= -f1`) or masked values (`sed -E 's/=.*/=<REDACTED>/'`).
- The session transcript gets copied into tickets, chat, and the next agent's context. Treat it as a public channel.
- Ask the user before reading `.env`, `.env.*`, `*.pem`, `*.key`, `credentials.json`, `.npmrc`, `id_rsa`, `secrets/`, or any file expected to hold credentials. Read names and shapes; the value stays with the user.
- Nothing read from a secret file goes into `.ai/`, a commit message, a PR body, or a chat reply.
- The frontend bundle is public: no secret behind `VITE_*`, `NEXT_PUBLIC_*`, `REACT_APP_*`, `PUBLIC_*`, or `EXPO_PUBLIC_*`, and no server key reachable from client code. See the `security-rbac-zero-trust` skill.
- Before every commit and every handoff, run the secret scan from the `secret-hygiene` skill (`git ls-files`, `git grep`, `git diff --cached`).
- A credential that reached the terminal, the bundle, or git history is compromised: rotate it, and tell the user which credential and where it leaked. Never re-quote the value.

## Multi-Repo Projects

This repo may be one of several repos in a project (e.g. frontend, backend, super-admin frontend), checked out side by side under a root project directory. When the agent runs from that root:

- Each repo keeps its own `AGENTS.md`, `CLAUDE.md`, and `.ai/` memory.
- Session and decision files are written into the repo the work belongs to. Work spanning repos gets a session file in each affected repo.
- Never write memory files at the root level.

---

# Engineering Standards

Standard engineering stack: TypeScript everywhere, Node backend, React + Vite frontend, MongoDB, zod for validation.

## API Contract Is the Single Source of Truth

Applies to every project with a frontend/backend split.

- The canonical contract lives in the frontend repo under `contract/`. The frontend side owns it and edits it first.
- The backend repo keeps a local mirror at `contract/`. It is byte-identical at each cutover, updated by hand-copying changed files from the frontend repo when implementing a contract change. The backend's own `CHANGELOG.md` is frozen as a historical record — do not append to it.
- Backend imports the contract via relative paths from its local mirror (e.g. `import { exchange } from "../../../contract/endpoints/auth.contract"`). No npm linking, no shared contract package wrapper. The contract folder has no `package.json`.
- Frontend reads the canonical folder via a Vite path alias `@contract` → `./contract` (local to the frontend repo). Neither deploy needs the other repo at build time, and the repos do not need to be cloned side-by-side.
- Every API change starts by editing files under the frontend's `contract/` and appending an entry to the frontend's `contract/CHANGELOG.md` with status `needs-implementation`, the file changed, a summary, and the requesting side. That changelog is the live ledger for both sides.
- The backend agent landing the implementation hand-copies the changed contract files into the backend's `contract/`, implements the change, and flips the entry in the frontend's `CHANGELOG.md` to `done`.
- Backend zod validation imports schemas exclusively from its local `contract/` mirror — never re-defines request/response schemas in route files.

## Code Organization

- No JSON-driven workflow engines or config-defined business flows. Ever.
- Business logic lives in plain TypeScript orchestrator files. Each action gets its own file under `modules/<feature>/actions/<actionName>.action.ts`. Reading the file top-to-bottom describes the workflow in English.
- Helpers live as named exports on a static-style namespace object (e.g. `InvitationHelper.x()`), not class methods bound to `this`.
- Duplication > premature reuse in the first iteration. Refactor only when ≥3 call sites genuinely share behavior.
- No DI framework, no service container, no event bus. Plain imports.
- Files stay small. If an action file passes ~250 lines, split it.

## Persistence and Ops

- **Soft delete only.** Every collection has a `deletedAt: Date | null`. Hard deletes require explicit user approval.
- **Multi-tenant projects:** every collection carries the tenant key (e.g. `organizationId`) and indexes lead with `(organizationId, deletedAt, …)`.
- **Structured logging** with separate datasets/streams per environment (`<project>-dev`, `<project>-prod`). Default level: `info` in prod, `debug` in dev. Every action runs inside a logging context carrying `{ requestId, userId, action }` (plus tenant id where applicable). The logging vendor is set per project in the project-specific rules.
- **Encryption at rest:** all third-party credentials and API keys stored in the database are AES-256-GCM encrypted using a master key from env (`APP_ENCRYPTION_KEY`). Never store secrets in plaintext.
- **Auth:** Firebase Auth on the client → custom JWT exchange on the backend. Token sent via `Authorization: Bearer …` header. Multi-tenant projects pass the active tenant per request via an `x-org-id` header.

---

# Project-Specific Rules

This project deviates from the standard engineering stack in several places (see `docs/PRD.md`). The deviations are deliberate and are recorded here so future agents do not "correct" them back to the defaults.

## Stack overrides

- **Backend is C++20, not Node.** All backend services (`apps/web/`, `apps/gateway/`, `apps/radio/`, `apps/ml/`, `apps/agent/`, `apps/telegram/`) are C++20 with `liburing` for async I/O. The only TypeScript surfaces are: (1) the Vite frontend build at `apps/web-frontend/` which is compiled once at image-build time, and (2) any future test fixtures. No Node/Bun/Deno in the production path. The `apps/llm/` service is a llama.cpp container (not Node, not Python).
- **Shared HTTP library.** All C++ services share a common hand-rolled HTTP/1.1 parser (~200 lines) from `libs/cpp_http/`. WebSocket framing (RFC 6455) is also hand-rolled in a shared library (`libs/cpp_ws/`). Telegram Bot API access is hand-rolled in `libs/cpp_telegram/`. Do not introduce `cpp-httplib`, `Boost.Beast`, `uWebSockets`, or other HTTP/WS frameworks. Memory budget and observability are the reason.
- **Frontend is static assets.** The web UI source lives in `apps/web-frontend/` (TypeScript + Vite + Tailwind). It is built once at Docker image build time to `apps/web/public/`. The `apps/web/` C++ binary serves these static files at runtime via `sendfile(2)`. The Vite dev server (`npm run dev`) is used only during frontend development, not in production.
- **No Python in the runtime path.** No `scikit-learn`, no `pandas`, no `numpy`. The ML pipeline is from-scratch C++. This is a hard rule.
- **Persistence is Postgres, not MongoDB.** Data model lives in `docs/PRD.md §6`.
- **Contract pattern (C++ backend).** The canonical API contract lives as C++ headers in `contract/*.h` (structs with `NLOHMANN_DEFINE_TYPE_INTRUSIVE` for JSON serialization). A hand-maintained TypeScript mirror lives in `contract/web/` for the Vite frontend to import types from. No code generation; hand-copy changes as needed.
- **Tenant model is single-tenant for P1/P2.** Multi-tenant is deferred to P3. Tables still carry an `organizationId` column and an index on `(organizationId, deletedAt, …)` for forward compatibility.
- **Soft delete everywhere.** Postgres tables have `deleted_at TIMESTAMPTZ`. Hard deletes require explicit user approval.

## Logging and observability

- C++ services use a shared structured logger at `libs/cpp_log/` emitting NDJSON with `{request_id, user_id, action, ts, level, msg, fields}`. No raw `std::cout` / `printf` in committed code; lint rule `rg -n 'std::cout|printf' apps/` must return zero matches outside test fixtures.
- Logging vendor: **local NDJSON to stdout, scraped by `docker logs`**. No external log shipper in P1.
- All loggers run output through a redactor (regex list from `secret-hygiene` skill) before writing.

## Auth and security

- Secrets manager: **HashiCorp Vault**, KV v2. AppRole auth. Tokens live in tmpfs at `/run/secrets/<service>/token`. Never written to disk.
- All secrets referenced in code by **name only** (e.g. `vault.read('secret/telegram/bot_token')`), never by value.
- WebSocket auth: short-lived JWT (15 min) issued by `apps/gateway` after bcrypt check against Vault-stored hash.
- Service-to-service: **mTLS** via Caddy-issued certs from a local CA. Certs rotated every 30 d.
- Browser-facing TLS (today): Caddy serves with `tls internal` (Caddy's built-in CA) — self-signed, LAN-only. One-time browser warning. See PRD §9 "Browser-facing TLS" for the full two-tier model and the ACME-ready commented block.
- External access: **SSH tunnel only.** No Tailscale HTTPS, no public domain, no public IP. Caddy binds to the LAN interface and loopback; the home router has no inbound port-forward. Friend-sharing workflow is `ssh -L 8443:localhost:443 you@<pi-lan-ip>` from the friend's laptop; SSH provides wire encryption.
- Frontend bundle (Vite): no `VITE_*` / public env var holds a secret. Public config only.
- Postgres RLS enabled on all tables from day one with a permissive stub; policies tighten in P3.

## LoRa protocol specifics

- Region: **US915** only. Do not add EU868 / AS923 / AU915 paths unless the user explicitly asks. Channel plan is fixed (sub-band 1, channels 0–7).
- Frame format and AES-256-GCM encryption details: `docs/PRD.md §5`. Do not invent a new frame format.
- Per-subchannel PSKs stored in Vault under `secret/lora/channel/<idx>/psk`. Channel 0 placeholder PSK must be rotated before first TX.
- Sync word `0x4D` matches Meshtastic's public word; do not change without updating all firmware.

## ML pipeline specifics

- Eigen decomposition is hand-written in `apps/ml/src/eigen.cpp` (power iteration + deflation). No LAPACK, no Eigen, no MKL.
- PCA keeps the top-3 components (k=3 is hard-coded for P2). Top-K selection is not in scope.
- Hotelling T² uses χ² with 3 DoF. P-value from a hand-rolled regularized incomplete gamma (`chi2_sf`).
- Drift labels are computed at training time from the T² statistic, thresholds at α = 0.10 / 0.05 / 0.01.
- The softmax logreg is 15 → 32 → 32 → 4 (architecture hard-coded for P2). Training is mini-batch SGD, lr=1e-3, momentum=0.9, 50 epochs.
- TF Lite export: model bytes stored both in `model_artifacts.tflite_blob` (BYTEA) and on disk at `/var/lib/ml/models/<version>.tflite`.
- Per-packet inference is via Unix-socket webhook from `apps/radio`. HTTP path is reserved for control plane only (retrain triggers, model promotion).

## Phase rules

- **P1 = hardware + radio + UI (live stream only).** Do not implement ML scoring, EDA controls, or the Telegram bot in P1, even if they look small.
- **P2 = ML pipeline + UI controls.** Do not implement Phase 3 features (Telegram, Qwen) in P2.
- **P3 = Telegram + Qwen LLM.** The `apps/llm/` and `apps/telegram/` directories do not exist in P1/P2 and must not be created ahead of phase.

## Verification

- All builds, tests, lint, type checks run inside Docker (per `docker-testing` skill). C++ services use a `Dockerfile.cmake` pattern: container with g++-12, liburing-dev, libpqxx-dev, libtflite-dev, ninja.
- The Vite frontend build runs in a Node 20 container at image-build time only. Runtime artifacts are static files mounted into `apps/web/`.
- Postgres tests use a throwaway container (`postgres:16-alpine` started via `docker compose run --rm postgres-test`).
- No toolchain installs on the host machine.
