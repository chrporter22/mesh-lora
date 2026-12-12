# Decision — Phase 3 Operational Intelligence: agent + telegram + Qwen

- **Date:** 2026-12-06
- **Decided by:** user (request: "update the llm telegram micro service as this [10. Phase 3 — Telegram + Qwen LLM + Operational Intelligence]")
- **Topic:** lorawan-mesh

## Decision: add `apps/agent/` (new C++ service) and re-anchor Phase 3 around a C++ agent + C++ Telegram bot, with `apps/llm/` remaining a llama.cpp container

Phase 3 expands the previously minimal P3 plan ("polling bot + llama.cpp container + Caddy route") into an Operational Intelligence layer. Two new architecture pieces land:

- **`apps/agent/`** — new C++20 + liburing service that owns intent routing, bounded context assembly, allowlisted tool execution, prompt templates, response caching, incident persistence, notification dispatch, and LLM unavailability handling.
- **`apps/telegram/`** — kept as C++20 + liburing (re-confirmed in this session — "the telegram bot backend should be cpp not node"), now also owning authorized-user enrollment, slash-command dispatch, conversation management, and outbound notification delivery.
- **`apps/llm/`** — confirmed as llama.cpp container hosting Qwen2.5-Coder-3B-Instruct Q4_K_M, OpenAI-compat HTTP on internal network only.

The Telegram bot does **not** contain AI orchestration logic. All LLM requests, tool selection, context assembly, and response generation pass through `agent`. This is a hard separation: the `telegram` service is a thin polling/send wrapper; everything AI happens in `agent`.

### Re-translation note

The user's pasted spec used TypeScript (`.ts`, `package.json`, `pino`) for the agent and Telegram services. User confirmed in Q&A that the bot backend is C++, and we extended the same rule to `apps/agent/` to keep the C++-everywhere principle intact (per the prior decision `.ai/decisions/lorawan-mesh/2026-12-06--cpp-everywhere-backend.md`).

Translation applied across the spec:

- `.ts` → `.cpp` + `.hpp` (header for declarations, .cpp for impl)
- `package.json` → `CMakeLists.txt`
- `pino` structured logger → `libs/cpp_log/`
- `ws` / `pg` / `jose` JS libraries → `libs/cpp_ws/`, `libpqxx`, hand-rolled HS256 (or `libjwt`)
- Telegram Bot API SDK → hand-rolled `libs/cpp_telegram/` (HTTPS client + Telegram-specific request shapes)
- `.md` prompt templates stay as `.md` (loaded at runtime; language-agnostic)

### Scope of Phase 3

The full spec (capabilities A–J, two-way Telegram, agent tool allowlist, event-driven notifications, dashboard integration, security model, performance constraints, implementation plan P3.1–P3.7, and P4 deferral list) lands in `docs/PRD.md` §10.1–§10.14.

Highlights:

- **10 capabilities** A–J for Qwen (drift investigation, EDA assistant, model review, infrastructure ops, radio diagnostics, sensor fault diagnosis, historical search, runbook assistant, automated incident summaries, model changelog generation). Each maps to one or more tools in the agent's allowlist.
- **10 tools** in the initial allowlist, all read-only: `get_drift_summary`, `get_feature_statistics`, `get_pca_explanation`, `get_model_comparison`, `get_packet_history`, `get_channel_health`, `get_system_health`, `get_latency_breakdown`, `get_incident_history`, `get_runbook`.
- **3 new Postgres tables**: `incidents`, `notifications`, `agent_conversations` (all with soft delete; conversation storage explicitly forbids secrets).
- **17 event types** for the internal event bus (drift, radio, sensor, ml, model, infrastructure, postgres, llm, incident).
- **12 slash commands** + free-text natural-language inbound.
- **Dashboard additions**: AI Assistant tab, Incidents tab, Notification Settings panel. All AI prose carries a persistent "AI generated — verify with source data" banner.
- **Hard isolation guarantee**: Qwen never reads Vault, never executes shell/SQL, never modifies radio/model/security state, never sends to unauthorized recipients.

### Why this architecture

- **Agent is the single AI orchestration chokepoint.** Putting intent routing, tool allowlisting, and prompt assembly in one C++ service means the security boundary is one file (`tool_allowlist.cpp`) and the audit trail is one writer (`agent`). Telegram stays thin and can't accidentally leak orchestration logic into its bot.
- **No synchronous LLM in the real-time path.** The radio→postgres→ml→drift_scores pipeline never awaits the LLM. Notifications and AI explanations are generated asynchronously in the agent after the fact. The 60 ms radio-to-score target is unaffected by Qwen being slow or offline.
- **C++ everywhere keeps the toolchain small.** Agent, telegram, radio, ml, web, gateway — one Dockerfile, one build pipeline, one set of lint rules. The user's confirmation ("the telegram bot backend should be cpp not node") extends to the agent naturally.
- **Deterministic fallback for LLM outages.** When Qwen is down, the event router still creates incidents, still delivers Telegram notifications (with the raw event payload as `ai_summary`), still answers `/status` via direct tool calls. This is implemented in `apps/agent/src/notifications/event_router.cpp` and the fallback-flag column noted in §11 R12.
- **Per-event-type cooldown prevents flood.** Stuck sensor or burst drift events can't fan out thousands of Telegram messages. Default 5-minute cooldown per `(event_type, channel_idx)`; configurable per category.
- **Bounded queue + request timeout prevents resource exhaustion.** Telegram's 30 msg/sec limit is honored by a bounded outbound queue.

### What this is NOT

- Not autonomous remediation. Qwen explains and recommends; it never acts on the radio, security, or model state. Promotion, key rotation, and configuration changes stay in the existing RBAC-controlled paths.
- Not retrieval-augmented generation (yet). RAG over repo docs and incident history is deferred to P4. P3 supports a fixed tool allowlist only.
- Not a multi-recipient system. P3 ships with one Telegram recipient group. Multiple groups with different policies is P4.
- Not a JS/Node surface. No `node`, no `tsc`, no `pino`, no `npm`. The build for `apps/agent/` and `apps/telegram/` is g++ + ninja + liburing-dev + libpqxx-dev + libcurl4-openssl-dev + libssl-dev + libjwt.

### Supersedes / relates to

- **Supersedes** the Phase 3 bullet list in PRD §10 (the original "Telegram + Qwen LLM" 6-bullet list) with the new §10.1–§10.14 spec.
- **Relates to** `.ai/decisions/lorawan-mesh/2026-12-03--architecture-decisions.md` (Qwen model selection — `Qwen2.5-Coder-3B-Instruct` Q4_K_M via llama.cpp, confirmed unchanged).
- **Relates to** `.ai/decisions/lorawan-mesh/2026-12-06--cpp-everywhere-backend.md` — this decision inherits the C++-everywhere rule and applies it to `agent` and the re-anchored `telegram`.
- **Relates to** AGENTS.md "Stack overrides" — updated to add `apps/agent/` to the C++ service list and `libs/cpp_telegram/` to the shared libs.
- **Does not affect** P1/P2 plan, firmware, `apps/radio/`, `apps/ml/`, `apps/web/`, `apps/gateway/`, `apps/llm/`, or `infra/vault/`/`infra/caddy/`.

### Open follow-up

- **`apps/agent/` tool schema language.** Whether to use `nlohmann/json` with `NLOHMANN_DEFINE_TYPE_INTRUSIVE` for tool argument types, or hand-rolled `to_json`/`from_json` in each tool header. Defer to first tool wire-up; pick the smallest dep that's consistent with the rest of the codebase.
- **Prompt templates location.** The four `prompts/*.md` files live in `apps/agent/prompts/` and are loaded at runtime by the agent. If the template surface grows beyond ~20 files, move them to `apps/agent/config/prompts/` and load via a small manifest. Defer until second iteration.
- **Telegram inline keyboards.** The spec mentions "Reply: /investigate /history /status /mute". Inline keyboard buttons (vs typing slash commands) would be a UX upgrade. Defer to P4 unless the user asks earlier.
- **Event bus transport.** Unix-socket is preferred, Postgres LISTEN/NOTIFY is the fallback. Pick one when the first event type is wired.
- **Audit row schema.** Every tool call writes an audit row. Decide if that lives in `incidents.context` (current plan) or a separate `agent_tool_calls` table. Defer to P3.2.
