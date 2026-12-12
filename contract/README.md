# contract/

Canonical C++ headers for the API contract (PRD §4 shared-code organization: `contract/` is header-only types, distinct from `libs/` which is linked code).

Used by every C++ backend service. The Vite frontend imports types from `contract/web/` via the `@contract/*` path alias in `apps/web-frontend/vite.config.ts`.

## Headers

- `envelope.h` / `envelope.cpp` — the `Envelope` union sent over WebSocket (PRD §8) and the P3 `incident` / `notification` envelope kinds (PRD §10).
- `packet_view.h` — split-out `PacketView` for services that only need the packet shape (e.g. apps/radio's local Unix-socket emit, apps/ml's per-packet inference path).
- `auth.h` — `LoginRequest`, `RefreshRequest`, `AuthTokens`, `AuthError` (PRD §9 auth).

## TS mirror

`web/envelope.ts` and `web/auth.ts` are hand-maintained. When the canonical C++ headers change, copy the changes by hand. A CI diff check is open follow-up (see `.ai/decisions/lorawan-mesh/2026-12-06--libs-and-contract-split.md`).
