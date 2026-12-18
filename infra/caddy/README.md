# Caddy reverse proxy

Caddy terminates browser-facing TLS and reverse-proxies to `apps/web` (HTTP) and `apps/gateway` (WebSocket). It also issues mTLS certs from a local CA for service-to-service calls on the `internal` Docker network — that's a separate concern documented in PRD §9 and AGENTS.md "Auth and security."

## Two cert modes, one Caddyfile

The Caddyfile in this directory ships with **self-signed (`tls internal`)** as the active default and a **commented-out ACME block** that flips to **public-CA certs via DNS-01** when needed.

### Mode 1 — self-signed (active today)

- Caddy serves a cert from its own built-in CA (`tls internal` directive).
- Works for any LAN hostname: `localhost`, `mesh-lora`, `mesh-lora.local`, `pi5`, anything ending in `.local`.
- Browser shows a one-time "not secure" warning; accept once.
- Cost: **$0/year**. Third-party dependency: **none**.
- Cert + key persist in the Caddy data volume; rotated/restart-safe.

### Mode 2 — ACME + DNS-01 (commented out, ready to flip)

- Uses Caddy's Go-native ACME client (no `certbot`, no Python).
- DNS-01 challenge works behind NAT / no inbound ports.
- Requires:
  - A public domain on a registrar that exposes a DNS API Caddy supports (Cloudflare, Route53, Porkbun, GoDaddy, DuckDNS, Gandi, Namecheap, ...).
  - The Caddy image rebuilt with the matching DNS plugin baked in.
  - The DNS provider API token stored in Vault at `secret/caddy/dns_api_token`, mounted at `/run/secrets/caddy/dns_api_token` (tmpfs, read-once at Caddy startup).
- Cost: domain registration (~`REDACTED:DOMAIN_COST`/year, not paid today).

The commented block is at the bottom of the Caddyfile with a runbook pointer. Flipping is a config edit + an image rebuild — no other architectural change.

## External access — SSH tunnel only

The Pi 5 has **no inbound ports forwarded** on the home router. The Caddy reverse proxy binds only to the LAN interface and loopback. Friends access the dashboard over an SSH tunnel:

```bash
# from the friend's laptop
ssh -L 8443:localhost:443 you@<pi-lan-ip>

# in the friend's browser
https://localhost:8443
```

- SSH provides wire encryption. The tunnel does not need a public cert.
- The browser cert warning still fires once on the friend's machine (because Caddy's internal CA isn't trusted by their browser). Accept once.
- The friend's browser sees `https://localhost:8443`, which is loopback — the Caddy self-signed cert covers `localhost` because that's listed in the Caddyfile.

Why this works without buying a domain: SSH is the trust boundary. The Caddy cert is just a TLS cert for the loopback-to-Caddy hop inside the SSH tunnel.

## Service-to-service mTLS (separate cert)

Caddy issues its own local-CA certs for inter-service calls. Services present these certs on the `internal` Docker network and Caddy (or a peer service) verifies them. Rotation is every 30 days, automated by Caddy. This is unrelated to the browser-facing cert — it never leaves the Docker network. See `.ai/decisions/lorawan-mesh/2026-12-06--cpp-everywhere-backend.md` for context.

## Running Caddy

The production `infra/` stack lands later as build-plan step 4 (see `.ai/sessions/lorawan-mesh/2026-12-09-1946--repo-review-and-leave-off-plan.md`). Until then:

- **Local LAN dev:** `apt install caddy` on the Pi 5, point it at `infra/caddy/Caddyfile`, restart.
- **Containerized dev:** `docker run -d --name caddy --network mesh-lora-internal -p 443:443 -p 80:80 -v $PWD/infra/caddy/Caddyfile:/etc/caddy/Caddyfile -v caddy_data:/data caddy:2` — `caddy:2` upstream image supports `tls internal` out of the box; no custom build needed for the default mode.
- **When ACME flips on:** the same `docker run` needs a custom image built with `xcaddy build --with github.com/caddy-dns/<provider>`. Add the `infra/caddy/Dockerfile` (not yet written) at that point.

## Operational hygiene

- Caddy reads the DNS provider API token from a file (`/run/secrets/caddy/dns_api_token`), not from an env var, so the token never appears in `docker inspect` output.
- The token path lives only when ACME is active. The current self-signed default needs zero Vault secrets.
- The `email` directive in the Caddyfile is consulted only when ACME is active; it's harmless under `tls internal`.
- The commented-out `acme_ca` line lets you flip to Let's Encrypt's staging directory for testing without burning production rate limits.
