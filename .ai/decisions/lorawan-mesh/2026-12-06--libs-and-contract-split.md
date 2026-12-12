# Decision — keep `libs/` and `contract/` as separate shared-code trees

- **Date:** 2026-12-06
- **Decided by:** user (clarifying question "should there be a combined shared directory of cpp models since web app and telegram will follow similar contracts and stack", answered "Keep libs/ + contract/ split")
- **Topic:** lorawan-mesh

## Decision: keep two top-level shared-code trees, do not consolidate

Shared C++ code is organized into two trees with non-overlapping responsibilities:

- **`libs/`** — linked C++ libraries. Each subdirectory is a static or header-only library that a service can `target_link_libraries(... cpp_xxx ...)`. Today: `cpp_http`, `cpp_ws`, `cpp_log`, `cpp_telegram`. Future mTLS helpers, postgres pool, JSON codec, etc. land here.
- **`contract/`** — header-only C++ types. The canonical API contract: envelopes, request/response DTOs, WebSocket message shapes. Services `#include "contract/<x>.h"` directly. A small hand-maintained TS mirror at `contract/web/` covers the Vite frontend.

### Why two trees, not one

The two concerns are different and should not be conflated:

- **`libs/` is behavior** — code that does work (parse an HTTP request, log a structured NDJSON line, send a Telegram API call). Linking it pulls in implementation, dependencies, and runtime cost.
- **`contract/` is shape** — types that cross service boundaries (the WebSocket `Envelope` union, `PacketView`, `DriftScoreView`, tool argument schemas). It is header-only, dependency-free, and trivially cheap to include.

Consolidating into one shared directory (e.g. `shared/`) would force every service to link infrastructure it doesn't need just to include a type it does need. Keeping them separate means:

- A service that only needs the wire types can `#include "contract/envelope.h"` without pulling in liburing, libpqxx, libcurl.
- A service that needs HTTP but doesn't emit WebSocket frames links `cpp_http` and `cpp_log` without dragging in `cpp_ws`.
- The `contract/` headers compile in <100 ms from scratch; the `libs/` CMake targets have non-trivial build cost.

### Why this matches the user's request

The user noted that `apps/web/`, `apps/gateway/`, `apps/agent/`, and `apps/telegram/` follow similar contracts (same Envelope union, same tool schemas) and stack (same liburing-based async loop, same NDJSON logger). That is exactly the case for shared code — but the *kind* of sharing differs by concern:

- Contract-level sharing → `contract/`. Header-only. All four services include the same headers.
- Infrastructure-level sharing → `libs/`. Linked. All four services link the same libs.

A combined "shared models" directory would blur the boundary between *shape* and *behavior* and make the build graph harder to reason about. Two trees, each with a single responsibility, keep both clean.

### What this is NOT

- Not a "monorepo shared utils" pattern. Each `libs/cpp_*` is a real library with its own `CMakeLists.txt`, its own test target, and its own version pin. They are not "utility grab-bags."
- Not a duplication of TS-style contract mirroring. The TS mirror in `contract/web/` is the only place TS appears in the contract layer, and it is hand-maintained, not generated.
- Not a one-tree-fits-all simplification. Three options were offered in the Q&A; the user chose the split. The other options (consolidated `shared/`, third `shared/cpp_models/` tree) are explicitly rejected for this project.

### Supersedes / relates to

- **Relates to** `.ai/decisions/lorawan-mesh/2026-12-06--cpp-everywhere-backend.md` — that decision moved every backend to C++ and introduced the `libs/cpp_http/` / `libs/cpp_ws/` / `libs/cpp_log/` shared libraries. This decision clarifies how that landscape is organized.
- **Relates to** `.ai/decisions/lorawan-mesh/2026-12-06--phase-3-operational-intelligence.md` — that decision added `apps/agent/` and `libs/cpp_telegram/`. Both land under the same split.
- **Updates** PRD §4 — added an explicit "Shared code organization (C++)" subsection explaining the two-tree rationale.
- **Updates** AGENTS.md — "Contract pattern (C++ backend)" and "Shared HTTP library" already reflect the split; no change needed.

### Open follow-up

- **Build graph documentation.** When `libs/cpp_http/` grows past ~500 lines, add a `libs/README.md` that documents the dependency graph between `cpp_*` libraries (e.g. `cpp_telegram` depends on `cpp_http` for the parser; `cpp_ws` depends on `cpp_http` for the connection state). Defer until the second library is added.
- **`contract/web/` TS mirror lag.** Today the mirror is hand-copied. If drift between `contract/*.h` and `contract/web/*.ts` becomes a problem, add a CI check that diffs the field names of each mirror pair. Defer until the third endpoint is wired.
- **JSON codec location.** Whether to add `libs/cpp_json/` (e.g. wrapping nlohmann/json or hand-rolled) or rely on `contract/*.h` to bring its own JSON serialization macros. Defer to first endpoint wire-up; pick whichever approach the rest of the codebase already uses.
