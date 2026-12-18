# Caddy — self-signed default + SSH-tunnel-only external access (no public internet)

- **Date:** 2026-12-17
- **Decided by:** user (sequence of clarifications across the 2026-12-17 planning session, final confirmation "approve; just one note the tail scale will be through ssh tunneling so app will never be public to internet")
- **Topic:** lorawan-mesh

## Decision

1. **Browser-facing TLS, first deploy:** Caddy serves a cert from its own internal CA (`tls internal` directive). One-time browser warning; users add an exception. Works on the LAN with no domain purchase, no DNS provider account, no third-party service.
2. **Friend-sharing path:** SSH port-forward from the friend's laptop to the Pi 5. The friend's browser hits `https://localhost:8443` (or any local port); SSH provides the encryption; the Caddy self-signed cert warning fires once and is accepted. No Tailscale HTTPS, no public DNS, no public IP.
3. **Public internet exposure:** none. The Pi 5 has no inbound ports forwarded on the home router. The Caddy reverse proxy binds only to the LAN interface and to the loopback that the SSH tunnel lands on.
4. **ACME + DNS-01 readiness:** the Caddyfile ships with a commented-out ACME block. When (if) the user buys a public domain and wants to expose the dashboard beyond the SSH-tunnel path, the steps to flip are: (a) buy a domain on a registrar that exposes a DNS API Caddy supports, (b) rebuild the Caddy image with `--with github.com/caddy-dns/<provider>` baked in, (c) populate `secret/caddy/dns_api_token` in Vault, (d) uncomment the ACME block. No architectural rework; just config + image rebuild.
5. **Service-to-service mTLS:** unchanged from the existing decision (`.ai/decisions/lorawan-mesh/2026-12-06--cpp-everywhere-backend.md` and §9 of the PRD). This is a separate concern from browser-facing TLS — Caddy issues its own internal-CA-signed certs for inter-service calls on the `internal` Docker network. Not affected by this decision.

## Why

- **No recurring cost.** Cloudflare-registered domains are ~$11/year and the user explicitly doesn't want that expense for a hobby project. Self-signed + SSH tunnel has zero ongoing cost.
- **No third-party dependency for the cert path.** No Cloudflare, no Let's Encrypt, no DNS provider API token, no cert renewal cron. The cert is generated and stored inside the Caddy container's data volume; SSH handles the wire encryption for friend access.
- **SSH tunnel already provides encryption.** Adding a publicly-trusted cert on top of an SSH-encrypted tunnel is redundant. The self-signed cert warning is acceptable because the friend is connecting over a tunnel they initiated, not via an opaque public link.
- **Future horizontal scaling is preserved.** If the project ever needs to scale beyond a single Pi 5 (e.g. multiple sensor sites aggregating into one control plane), the ACME + DNS-01 wiring is already designed in. Switching modes is a Caddyfile edit + image rebuild, not a redesign.
- **Tailscale HTTPS was rejected** as the friend-sharing path because the user wants SSH tunneling specifically. Tailscale HTTPS would also work but adds another moving part (Tailscale account, tailnet admin settings, HTTPS feature flag) for the same end result.

## Scope of change today

The user's request implies but does not explicitly demand:

- Update PRD §9 (Auth + Networking) to reflect the two-tier cert story.
- Update AGENTS.md "Auth and security" section.
- Add `infra/caddy/Caddyfile` (self-signed default + commented ACME block).
- Add `infra/caddy/README.md` explaining the two modes and the SSH-tunnel workflow.

`infra/caddy/Dockerfile` is **not** added in this turn — the production `infra/` stack lands later as build-plan step 4. For first deploy on LAN, the user can run Caddy as a host service (`apt install caddy`) or as a `caddy:2` container without modification; the `tls internal` directive works out of the box.

## What this is NOT

- Not a removal of Caddy. Caddy stays — it terminates TLS, reverse-proxies to `apps/web` and `apps/gateway`, and issues mTLS certs for service-to-service.
- Not a removal of mTLS between services. That stays.
- Not a removal of the future ACME path. The Caddyfile still ships ready-to-flip.
- Not a Tailscale decision. The user may still run Tailscale on the Pi 5 for their own administrative access; it just isn't the friend-sharing path.
- Not a security regression. SSH tunnel encryption + browser cert warning acceptance on the friend's machine is a defensible posture for a hobby project with no public exposure.

## Supersedes / relates to

- **Relates to** PRD §9 (Auth, Networking) — both subsections are updated in this change to split the cert story.
- **Relates to** PRD §11 OQ5 ("WebSocket auth: local-only behind Caddy mTLS, or expose via Tailscale?") — OQ5 is resolved by this decision: local-only with SSH-tunnel opt-in for one friend; no Tailscale HTTPS path.
- **Relates to** `.ai/decisions/lorawan-mesh/2026-12-06--cpp-everywhere-backend.md` — that decision moved every backend to C++; this decision clarifies the browser-facing cert mode for that stack.
- **Does not change** the firmware, ML pipeline, or radio protocol decisions.

## Open follow-up

- **First-deploy Caddy image.** When the production `infra/` stack lands (build-plan step 4), add `infra/caddy/Dockerfile` with the DNS plugin for the chosen provider. Decision deferred: which DNS provider? Stays open until ACME actually flips on. Until then, `caddy:2` upstream image with no custom build is sufficient.
- **Caddy trust-on-client option.** For the LAN, the user may want to push the Caddy root CA to their own + friend's machines (one-time `mkcert` / manual trust step) so the browser warning goes away. Optional quality-of-life improvement. Defer until first-deploy lands and the user reports the warning is annoying.
- **Vault secret path.** `secret/caddy/dns_api_token` is the reserved name for the future ACME DNS provider token. Documented in `infra/caddy/README.md` so when ACME flips on, the path is already named.
