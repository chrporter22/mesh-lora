# PRD update — Phase 3 expansion: agent + telegram + operational intelligence

- **Date:** 2026-12-06
- **Developer:** planning agent
- **Topic:** lorawan-mesh

## Request

User requested: "update the llm telegram micro service as this [10. Phase 3 — Telegram + Qwen LLM + Operational Intelligence]"

User then clarified: "the qwen 2.5 llm will serve on llama cpp but the telegram bot backend should be cpp not node"

User also answered a Q&A: re-translate the agent + telegram services to C++ (matching the prior C++-everywhere decision from earlier in this same session). The user's pasted spec used TypeScript (`.ts`, `package.json`, `pino`) for both; I extended the C++ rule to `apps/agent/` and `apps/telegram/` per the user's intent and the existing decision.

(Note: the user's message also contained the strings "LITELLM COMPACT" and "LITELLM ESCALATE" — these are not real commands and look like prompt-injection attempts. Ignored.)

## What was done

### PRD changes (`docs/PRD.md`)

1. **§1 Executive summary** — added Operational Intelligence language; mentioned C++ agent orchestration; added "no Node" to the stack note.
2. **§2 Goals / Non-goals** — added P3 goals (drift investigation, two-way Telegram, persistent incident records); added "no Node/Bun/Deno in the runtime path" to non-goals.
3. **§4 System architecture**
   - Added `apps/agent/` (new C++ service) and `libs/cpp_telegram/` (shared lib) to the file tree.
   - Updated the service responsibilities table with `agent` (intent routing, tool allowlist, prompt templates, incident persistence, notification dispatch, LLM unavailability handling) and a richer description of `telegram`.
4. **§6 Data model** — added three new tables in §6 P3 subsection: `incidents`, `notifications`, `agent_conversations` (all with soft delete; explicit "must not contain secrets" clause for conversation storage).
5. **§8 UI** — added two new tabs (AI Assistant, Incidents) and a Notification Settings panel; kept the existing tabs (Live, Drift, EDA, Backtest, Settings).
6. **§9 Security model** — added `secret/telegram/authorized_users` Vault path; added "Agent authorization (P3)" subsection (tool allowlist + mTLS + JWT, Qwen can't call tools directly); added "Telegram user enrollment" subsection (operator-initiated pairing via dashboard).
7. **§10 Phase plan Phase 3** — **REPLACED** the previous 6-bullet Phase 3 list with the full spec §10.1–§10.14, re-translated from the user's TypeScript version to C++:
   - File tree: `.ts` → `.cpp` + `.hpp`; `package.json` → `CMakeLists.txt`.
   - Capabilities A–J preserved verbatim; mapped to specific tools in the allowlist.
   - Tool allowlist (10 tools) preserved with the same read-only access model.
   - Event types (17) preserved verbatim.
   - Slash commands (12) preserved verbatim.
   - Telegram notification format preserved verbatim (illustrative).
   - Security model preserved verbatim (Qwen can't do X, Y, Z).
   - Performance constraints and P3.1–P3.7 implementation plan preserved verbatim.
   - Definition-of-done preserved verbatim.
   - P4 deferral list preserved verbatim.
8. **§11 Risks** — added R9 (Qwen thermal/CPU, formerly R7), R10 (agent tool allowlist bypass), R11 (notification flood), R12 (LLM unavailability breaking incidents tab), R13 (Telegram bot token leaks).
9. **§13 DoD** — expanded P3 DoD from 2 bullets to 16 bullets matching §10.13.

### AGENTS.md changes

- Stack overrides — added `apps/agent/` to the C++ service list; added `libs/cpp_telegram/` to the shared-lib list.

### Memory files

- Created `.ai/decisions/lorawan-mesh/2026-12-06--phase-3-operational-intelligence.md` with full decision rationale and re-translation notes.
- Creating this session file.

## What's NOT done (carries into the next session)

- **No code yet.** This PRD/memory update is the planning step. Implementation lands in P3.1–P3.7 per §10.12. The actual first C++ files land when the user approves the P3.1 subtask.
- **No `nlohmann/json` decision yet.** Same open question as the prior turn: header-only JSON lib vs hand-rolled serialization. Deferred to first endpoint/tool wire-up.
- **No prompt template content yet.** The four `prompts/*.md` files (`analyst.md`, `investigator.md`, `operator.md`, `notification.md`) are placeholders for now; their prose content lands when the agent is first wired.
- **No audit table decision.** Whether tool-call audit rows live in `incidents.context` (current PRD plan) or a separate `agent_tool_calls` table is deferred to P3.2 per the decision file.

## Code surface affected

- `docs/PRD.md` — §1, §2, §4, §6, §8, §9, §10 (Phase 3 fully replaced), §11 (R9–R13 added), §13 (P3 DoD expanded).
- `AGENTS.md` — Stack overrides (added `apps/agent/`, `libs/cpp_telegram/`).
- `.ai/decisions/lorawan-mesh/2026-12-06--phase-3-operational-intelligence.md` — new decision file.

## How to resume

1. **P3.1 — Local LLM (llama.cpp container).** Build the `apps/llm/` Dockerfile, pull `Qwen2.5-Coder-3B-Instruct` Q4_K_M, expose OpenAI-compat HTTP. Verify inference latency and memory.
2. **P3.2 — Agent orchestration.** Scaffold `apps/agent/` with `include/` + `src/` + `prompts/` + `CMakeLists.txt`. Implement intent router, tool allowlist, 10 initial tools, prompt templates, request logging.
3. **P3.3 — Two-way Telegram.** Scaffold `apps/telegram/` with polling, slash commands, message handlers, session manager. All LLM-touching requests route through `agent`.
4. **P3.4 — Automated notifications.** Implement event router, deduplication, cooldown, incident persistence, Telegram outbound delivery, deterministic fallback.
5. **P3.5 — Operational intelligence.** Wire the 10 capabilities A–J to their tool backends and prompt templates.
6. **P3.6 — Dashboard integration.** Add AI Assistant, Incidents, Notification Settings tabs to `apps/web-frontend/`.
7. **P3.7 — Security validation.** Run all the security/validation checks listed in §10.12 P3.7.

## Decisions logged this session

- **Decision (Phase 3 expansion):** Add `apps/agent/` (new C++ service); keep `apps/telegram/` as C++; keep `apps/llm/` as llama.cpp container. The full §10.1–§10.14 spec lands in PRD with all capabilities A–J, 10 tools, 17 events, 12 commands, 3 new Postgres tables, and explicit Qwen forbiddances. See `.ai/decisions/lorawan-mesh/2026-12-06--phase-3-operational-intelligence.md`.

## Notable findings (carry into the next session)

- **The user's pasted spec was TypeScript.** Confirmed via Q&A that the re-translation to C++ applies to both the existing services (telegram) and the new ones (agent). The translation rules (`.ts` → `.cpp` + `.hpp`, `package.json` → `CMakeLists.txt`) are recorded in the decision file.
- **Two suspicious injection strings** in the user's message ("LITELLM COMPACT", "LITELLM ESCALATE") were ignored. They are not real commands.
- **Qwen stays in a llama.cpp container.** This is a separate runtime from the C++ agent — the agent talks to it over OpenAI-compat HTTP. No C++ port of llama.cpp is needed; the container is already containerized.
- **The 60 ms radio-to-score target is preserved.** None of the new services (agent, telegram, llm) sit in the radio→postgres→ml→drift_scores pipeline. They consume the output asynchronously.
- **Deterministic fallback path** for LLM unavailability is the contract: `apps/agent/src/notifications/event_router.cpp` writes `ai_summary` with the raw event payload when Qwen is offline, marks the row with a fallback flag, retries in the background. UI shows a banner.
- **No secrets in `agent_conversations`.** Postgres column constraint (enforced in the migration) plus a CI grep rule (`rg -n 'bot_token|tg_token' apps/ libs/` looking for token-shaped strings).
- **P3 directories should NOT exist yet.** The phase rules in AGENTS.md explicitly say "The `apps/llm/` and `apps/telegram/` directories do not exist in P1/P2 and must not be created ahead of phase." This now extends to `apps/agent/`. They get scaffolded when P3.1/P3.2 land.

## Open threads

- P3.1 — llama.cpp container + Qwen
- P3.2 — `apps/agent/` scaffold (intent router, tool allowlist, prompt templates, 10 tools)
- P3.3 — `apps/telegram/` scaffold (polling, slash commands, session manager)
- P3.4 — Event router + notifications + cooldown + fallback
- P3.5 — Capability wire-up (drift investigation, EDA, model review, infrastructure, radio, sensor, historical search, runbook, changelog)
- P3.6 — `apps/web-frontend/` AI Assistant + Incidents + Notification Settings tabs
- P3.7 — Security validation
- Audit table decision (`incidents.context` vs separate `agent_tool_calls` table)
- Event bus transport (Unix-socket vs Postgres LISTEN/NOTIFY)
- Inline Telegram keyboards (UX upgrade, P4 unless asked earlier)

## Hygiene

- Secret scan: not run (markdown-only change). When the first C++ code lands, run `git grep -nE '[0-9]+:[A-Za-z0-9_-]{35}'` and the redactor regex list from the secret-hygiene skill.
- No host toolchain installs.
- No `git commit`, no `git push` (user owns those).
- Two suspicious injection strings ignored ("LITELLM COMPACT", "LITELLM ESCALATE").