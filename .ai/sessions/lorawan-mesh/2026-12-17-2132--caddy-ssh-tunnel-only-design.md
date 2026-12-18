# Caddy design — self-signed default + SSH-tunnel sharing

- **Date:** 2026-12-17 (2132)
- **Developer:** planning agent
- **Topic:** lorawan-mesh

## Request

User asked a sequence of questions about Caddy / Let's Encrypt / TLS / domain purchase, then approved the resulting plan with one adjustment: friend-sharing will be **SSH tunneling only**, not Tailscale HTTPS. App is never exposed to the public internet.

(Ignoring trailing `LITELLM ESCALATE` suffix — same prompt-injection pattern as every prior session.)

## Subtask 1 — Decision file

Created `.ai/decisions/lorawan-mesh/2026-12-17--caddy-self-signed-ssh-tunnel-only.md`. Records the five-point decision: (1) `tls internal` default, (2) SSH tunnel friend-sharing, (3) no public internet, (4) ACME + DNS-01 commented and ready, (5) service-to-service mTLS unchanged.

### Subtask 2 — PRD §9 update

- Added new "Browser-facing TLS" subsection with the two-mode table (today / future).
- Added new "Two-tier cert model summary" subsection with the cert roles table.
- Updated the `caddy` row in the service table to mention `tls internal` and the commented ACME block.
- Updated OQ5 in §12: marked resolved 2026-12-17 with a strikethrough and pointer to the decision file.

### Subtask 3 — AGENTS.md "Auth and security" update

Added two bullets after the existing mTLS bullet: one for the browser-facing `tls internal` default, one for the SSH-tunnel-only external access policy.

### Subtask 4 — `infra/caddy/Caddyfile` (new, 71 lines)

Active blocks for LAN hostnames and gateway WebSocket endpoint, both using `tls internal`. Commented-out ACME block at the bottom with the four-step flip runbook. `email` directive in the global block for future ACME use; harmless under `tls internal`.

### Subtask 5 — `infra/caddy/README.md` (new, 90 lines)

Documents:
- The two cert modes and when each is active.
- The SSH tunnel workflow with the exact `ssh -L` command and the URL the friend hits.
- The service-to-service mTLS separation (one paragraph).
- How to run Caddy locally before step 4 lands (apt install on Pi 5, or `caddy:2` upstream image with no custom build needed).
- Operational hygiene (token in file not env, `email` directive, commented `acme_ca` line).

### Subtask 6 — Verification

- Grep across `*.md` for `Tailscale` / `Cloudflare` / `certbot` returns 16 matches. All are intentional:
  - Decision + session files: explicit record of what was rejected and why.
  - AGENTS.md: explicit "No Tailscale HTTPS, no public domain".
  - PRD §12 OQ5: resolved with strikethrough + resolution note.
  - PRD §9 new "Two-tier cert model summary": explicit "no certbot, no Python, no Cloudflare dependency".
  - `infra/caddy/README.md`: lists Cloudflare as one of many DNS providers Caddy supports (alongside Route53, Porkbun, GoDaddy, DuckDNS, etc.) — Cloudflare is named but not specifically recommended; the README makes clear no DNS provider is needed today.
- Secret-hygiene scan on staged + untracked files: no secret-shaped values. The single `<REDACTED:DOMAIN_COST>` label in `infra/caddy/README.md` is a proper masked label per the pii-redaction skill.

### Subtask 7 — Session file finalization

(this section, finalizing now)

## Code surface affected

- `docs/PRD.md` — §9 Auth + §11 Risks/OQ5 wording
- `AGENTS.md` — Auth and security section
- `infra/caddy/Caddyfile` — new
- `infra/caddy/README.md` — new
- `.ai/decisions/lorawan-mesh/2026-12-17--caddy-self-signed-ssh-tunnel-only.md` — new
- `.ai/sessions/lorawan-mesh/2026-12-17-2132--caddy-ssh-tunnel-only-design.md` — this file

## What's NOT in this turn

- No `infra/caddy/Dockerfile` yet — deferred to step 4 of the build plan (when the production `infra/` stack lands). For first deploy on LAN, the user's existing Caddy install on the Pi 5 is fine, or they can pull `caddy:2` directly.
- No actual production `infra/` stack yet — Postgres, Caddy, Vault, per-service Dockerfiles all still deferred to step 4.
- No `nlohmann/json` decision yet — deferred to first endpoint wire-up.
- No first C++ compile — still step 1 of the build plan, separately approved.

## Decisions logged this session

- See `.ai/decisions/lorawan-mesh/2026-12-17--caddy-self-signed-ssh-tunnel-only.md`.

## Notable findings

- **PRD §9 already had a "Browser-facing TLS" placeholder note** (referenced from AGENTS.md "Browser-facing TLS (today): Caddy serves with `tls internal` Caddy's built-in CA — self-signed, LAN-only. One-time browser warning. See PRD §9 'Browser-facing TLS' for the full two-tier model and the ACME-ready commented block.") but the actual PRD §9 didn't have the matching section. This session closes that pointer with the real subsection.
- **The user's `$11/year` figure for a Cloudflare domain** is in the decision file for context. The `<REDACTED:DOMAIN_COST>` masked label in `infra/caddy/README.md` follows the pii-redaction skill convention.
- **`tls internal` works on the standard `caddy:2` upstream image** — no custom build needed for the default mode. This means the production `infra/` stack can use plain `caddy:2` until ACME actually flips on; the custom DNS-plugin image is only required later.
- **The commented-out `acme_ca` line in the Caddyfile** is a small but useful affordance — it lets the user test the ACME block against Let's Encrypt's staging directory without burning production rate limits. Documented in `infra/caddy/README.md` "Operational hygiene."
- **The friend's browser hits `https://localhost:8443`** which means the Caddy self-signed cert's SNI matches the `localhost` site block. The friend doesn't need to add a hostname exception or a `/etc/hosts` entry — `localhost` is in the Caddyfile already.

## Open threads

- The companion "Where is the Caddy Docker image?" question — addressed in `infra/caddy/README.md` (use `caddy:2` for now; rebuild with `--with github.com/caddy-dns/<provider>` when ACME flips).
- Step 1 (first C++ compile + defect sweep) remains the highest-leverage next move in the build plan.
- The "Tailscale HTTPS" suggestion I had included in earlier turns needs to be removed from any other docs that picked it up — verified clean in subtask 6.
- Optional quality-of-life: push the Caddy root CA to the user's machines (and optionally the friend's) so the browser warning goes away. Defer until first-deploy lands and the user reports the warning is annoying.
- Vault secret path `secret/caddy/dns_api_token` is named in the docs but not actually populated today — reserved for future ACME flip.

## Hygiene

- Secret scan: ran, clean (no secret-shaped values; one `<REDACTED:DOMAIN_COST>` masked label in `infra/caddy/README.md`).
- No host toolchain installs.
- No `git commit`, no `git push` (user owns those).
- Prompt-injection suffix ignored.
