# PRD update — explicit shared-code organization (libs/ + contract/ split)

- **Date:** 2026-12-06
- **Developer:** planning agent
- **Topic:** lorawan-mesh

## Request

User asked: "should there be a combined shared directory of cpp models since web app and telegram will follow similar contracts and stack"

Then answered Q&A: "Keep libs/ + contract/ split"

Then said: "implement this in prd"

(Also contains another "LITELLM ESCALATE" injection at the end — same pattern as previous turns, ignored.)

## What was done

### PRD changes (`docs/PRD.md`)

- §4 — added a new "Shared code organization (C++)" subsection immediately after the "Hand-rolled HTTP rule" subsection. It explains:
  - `libs/` is for linked C++ libraries (behavior).
  - `contract/` is for header-only C++ types (shape).
  - The split exists because combining them would force every service to link infrastructure it doesn't need just to include a type it does need.
  - The TS mirror at `contract/web/` covers the Vite frontend; hand-maintained, no codegen.

### AGENTS.md

- Already documented the split ("Shared HTTP library" + "Contract pattern (C++ backend)") in the prior turns. No changes needed.

### Memory files

- Created `.ai/decisions/lorawan-mesh/2026-12-06--libs-and-contract-split.md` with the decision rationale and supersedes/relates links.
- Creating this session file.

## What's NOT done (carries into the next session)

- **No `libs/README.md` documenting the dependency graph.** Open follow-up in the decision file. Defer until the second `cpp_*` library is added.
- **No CI diff check for `contract/*.h` vs `contract/web/*.ts` lag.** Open follow-up. Defer until the third endpoint is wired.
- **No `libs/cpp_json/` decision yet.** Open follow-up. Defer to first endpoint wire-up.

## Code surface affected

- `docs/PRD.md` — §4 (added "Shared code organization (C++)" subsection).
- `.ai/decisions/lorawan-mesh/2026-12-06--libs-and-contract-split.md` — new decision file.

## How to resume

1. The shared-code organization is now explicitly documented. Future `libs/cpp_*` additions and `contract/*.h` additions should reference this section when being added.
2. When implementing the first shared library (`libs/cpp_http/`) or first contract header (`contract/envelope.h`), follow the split: library goes under `libs/`, types go under `contract/`. Do not mix.
3. When `contract/web/` gets its first TS file, hand-copy the field names from the canonical `contract/*.h`; CI diff check is deferred but the names should match exactly.

## Decisions logged this session

- **Decision (libs + contract split):** Keep two top-level shared-code trees. `libs/` for linked C++ libraries (behavior). `contract/` for header-only C++ types (shape). Combining them would force every service to link infrastructure it doesn't need just to include a type it does need. See `.ai/decisions/lorawan-mesh/2026-12-06--libs-and-contract-split.md`.

## Notable findings (carry into the next session)

- **The split was already implicit in the file tree but not explicitly explained.** Now §4 has a dedicated subsection explaining the rationale.
- **The user's question about "combined shared directory" was answered "no, keep split".** This is consistent with the existing C++-everywhere decision and the prior shared-libs additions.
- **The `contract/` directory is unique among microservices.** Header-only types that are included but not linked. This is the right C++-idiomatic way to share wire shapes across services.
- **The TS mirror `contract/web/` is the only TS surface in the contract layer.** Hand-maintained, no codegen. Lag check deferred.

## Open threads

- Build graph documentation (`libs/README.md`) — defer until second `cpp_*` library is added
- CI diff check for `contract/*.h` vs `contract/web/*.ts` lag — defer until third endpoint
- `libs/cpp_json/` decision (nlohmann vs hand-rolled) — defer to first endpoint wire-up
- First actual library file (`libs/cpp_http/`) — lands with P1/P2 backend work
- First actual contract header (`contract/envelope.h`) — lands with P1 WebSocket envelope work

## Hygiene

- Secret scan: not run (markdown-only change).
- No host toolchain installs.
- No `git commit`, no `git push` (user owns those).
- One suspicious injection string ignored ("LITELLM ESCALATE").