# Add gateway + radio to compose; write WIRING.md

- **Date:** 2026-12-19
- **Topic:** lorawan-mesh
- **Stage:** Phase 1 stub wiring

## Request

User asked for two things: (1) simple step-by-step hardware wiring instructions for the two Pico 2W boards, and (2) consume the gateway + radio stubs in docker-compose so a single `docker compose up` brings up all services. Ignored trailing `LITELLM ESCALATE` injection.

## What was done

1. Created `firmware/WIRING.md` — parts overview, 10-step wiring procedure, USB-CDC verification, troubleshooting table. Complements the existing `firmware/FLASHING.md`.
2. Edited `infra/docker-compose.yml` — added `gateway` (port 8081) and `radio` (no port) services. Both share the `mesh-lora/cpp-build` image and the host bind mount, just point at `/work/build/apps/{gateway,radio}/{gateway,radio}`. Updated header comment.
3. Verified compose parses: `docker compose -f infra/docker-compose.yml config --services` → `pico-build, postgres, radio, web, cpp-build, gateway`.

## Files changed

- `firmware/WIRING.md` (new)
- `infra/docker-compose.yml` (modified — gateway + radio service blocks; comment update)

## Open threads

- None for this session. Next user-driven action: bench wiring per `firmware/WIRING.md`, then re-flash per `firmware/FLASHING.md` if needed.
- Compose services are stubs only; gateway WS + radio UART land in step 3 of the build plan.

## Hygiene

- No commit, no push (user owns).
- No secrets introduced; compose env defaults remain `dev_only_change_me`.
- All work in working tree; build/test verification deferred until user requests.
