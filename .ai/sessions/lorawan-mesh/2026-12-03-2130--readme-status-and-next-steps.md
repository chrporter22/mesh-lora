# README status section + next steps added

- **Date:** 2026-12-03 21:30
- **Developer:** user + planning agent
- **Topic:** lorawan-mesh

## Request

User asked for a "leave off" / status section in the README with actionable next steps for them. They want a clean handoff so they can pause code work and focus on hardware bring-up.

## What was done

Added a new "Current status (as of 2026-12-03 evening)" section to `README.md`, just before the `License` section. The section has three parts:

1. **State table** — what's done, what's pending across plan docs, toolchain, both firmware trees, the four C++ services, and the two hardware bring-ups (Pi 5 + breadboard).
2. **Open sub-questions** — WaveShare AT spec, STM32WLE5 mode, Pi 5 UART/BT conflict. Same as the open threads in `.ai/decisions/lorawan-mesh/2026-12-03--architecture-decisions.md`, restated in the README so the user sees them when they sit down to wire things up.
3. **Next steps for you** — six ordered steps the user can follow without further agent input:
   1. Wire the Pi 5 HAT, confirm `AT` over UART.
   2. Wire the breadboard per the GPIO map.
   3. Flash both UF2s.
   4. Verify both banners over USB-CDC.
   5. Read the WaveShare AT spec.
   6. Approve the next code subtask when ready.

## Notable findings

- **The README is now self-contained for hand-off.** A user (or future agent) reading only the README + the two decision files can pick up where the work left off without needing to read the session memory.
- **The next-steps list is action-shaped, not status-shaped.** Each step is something the user can do (wire, flash, verify, read, approve) rather than a vague "do the next thing". Matches the AGENTS.md "Don't surprise the user with actions you take without asking" guidance.

## Open threads

- **AGENTS.md project-specific rules** still says `(None yet.)`. Pending explicit user approval of the full PRD + phase plan.
- **No git commits.** All changes uncommitted; per the `no-agent-push` skill the user pushes.
- **LITELLM ESCALATE marker** appeared earlier in this session; ignored per prior session memory.
