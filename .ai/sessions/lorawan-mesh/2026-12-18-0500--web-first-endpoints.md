# Step 2 — apps/web first endpoints (static serve + auth login)

- **Date:** 2026-12-17 → 2026-12-18 (continuation from step 1)
- **Developer:** planning agent
- **Topic:** lorawan-mesh

## Request

User approved step 2 of the build plan from the 2026-12-09 review: `apps/web` static serve + real auth handler. Approved five key decisions:

1. HTTP server model: **threaded, blocking IO** (not liburing).
2. bcrypt library: **apt libbcrypt-dev** — later deviated to glibc `crypt_r` (libcrypt) because Debian bookworm doesn't ship libbcrypt-dev (see "Notable: libbcrypt-dev unavailable").
3. JWT secret + Postgres URL: **env vars** (placeholder until Vault lands in step 6).
4. Postgres for step 2: **add users table + spin up postgres in compose**.
5. Endpoint scope: **`/`, `/assets/*`, `/api/auth/login`, `/api/health`**.

(Ignoring trailing `LITELLM ESCALATE` injection — same pattern as step 1.)

## Plan

```
S2.1  Dockerfile: bcrypt lib + rebuild
S2.2  cpp_http::Server::run() real impl (threaded, blocking)
S2.3  apps/web/src/router.cpp — route table
S2.4  apps/web/src/static_serve.cpp — path resolve (URL-decode, .. reject, MIME)
S2.5  server.cpp — sendfile(2) on Response.file_path
S2.6  PRD §6 users table + infra/postgres/init.sql
S2.7  apps/web/src/auth.cpp — bcrypt + JWT + libpqxx
S2.8  libs/cpp_log/src/redact.cpp — real impl (sensitive keys + JWT/bcrypt/hex shapes)
S2.9  apps/web/src/main.cpp — wire env vars → Server::run()
S2.10 Tests: test_static_serve, test_router, test_auth, test_server
S2.11 infra/docker-compose.yml: postgres + web services
S2.12 Verify: build + ctest + lint + secret scan
```

## Code surface (planned)

```
infra/Dockerfile.cpp                         modified (libcrypt link path)
docs/PRD.md §6                               modified (users table + RLS stub)
infra/postgres/init.sql                      new
infra/docker-compose.yml                     modified (postgres + web services)
libs/cpp_http/include/cpp_http/server.h      modified (real API)
libs/cpp_http/src/server.cpp                 rewritten (threaded + sendfile)
libs/cpp_http/CMakeLists.txt                 modified (test_server target)
libs/cpp_http/tests/test_server.cpp          new
libs/cpp_log/include/cpp_log/redact.h        modified (key+value API)
libs/cpp_log/src/redact.cpp                  rewritten (real regex list)
libs/cpp_log/src/log.cpp                     modified (pass key to redact)
libs/cpp_log/tests/test_log.cpp              rewritten (redact test coverage)
apps/web/CMakeLists.txt                      restructured (web_lib static lib)
apps/web/include/web/router.h                new
apps/web/include/web/auth.h                  rewritten
apps/web/include/web/static_serve.h          rewritten (real API)
apps/web/include/web/config.h                unchanged
apps/web/src/router.cpp                      new
apps/web/src/static_serve.cpp                rewritten (real impl)
apps/web/src/auth.cpp                        rewritten (bcrypt + JWT + libpqxx)
apps/web/src/main.cpp                        rewritten (real Server wiring)
apps/web/src/seed_admin.cpp                  new (idempotent admin seeder)
apps/web/tests/test_static_serve.cpp         new
apps/web/tests/test_router.cpp               new
apps/web/tests/test_auth.cpp                 new
.ai/sessions/lorawan-mesh/2026-12-17-2XXX--web-first-endpoints.md   this file
```

## Notable: libbcrypt-dev unavailable

The user-approved "apt libbcrypt-dev" path failed at build time: `apt-get install libbcrypt-dev` returns `E: Unable to locate package libbcrypt-dev` on Debian bookworm. The package was removed from Debian's main archive (the original maintainer stepped back; the package is now orphaned). `bookworm-backports` doesn't carry it either.

**Fallback chosen:** use glibc's built-in `crypt_r()` (in `libcrypt`), which supports bcrypt since glibc 2.36. Debian bookworm ships glibc 2.36, so no external library is needed. The Dockerfile was reverted to its previous package list (no `libbcrypt-dev`); `apps/web` links `-lcrypt`.

**Compatibility note:** glibc on Debian bookworm (2.36) only supports the `$2a$` bcrypt prefix. The `$2b$` and `$2y$` prefixes return `*0` (failure). `web::bcrypt_hash` uses `$2a$` (the PHP-fixed variant; widely interop-compatible).

**Verification:** `/work/build/apps/web/test_auth` runs `bcrypt_hash(cost=10)` + `bcrypt_verify` round-trip; passed.

## Notable: cpp_log redactor API change

`cpp_log::redact()` now takes `(key, value)` instead of just `(value)`. The logger (`log.cpp`) was updated to pass the field key. Sensitive field names (`password`, `secret`, `token`, `psk`, `api_key`, `access_token`, `refresh_token`, `bcrypt_hash`, `jwt_secret`) trigger masking by name even for short values like `"letmein"`. Value-shape rules (JWT, bcrypt hash, long hex) still mask regardless of key.

This means the test fixture in `test_log.cpp` had to be retuned: variable assignments like `std::string password = extract_json_string(...)` were correctly NOT redacted (the value isn't a secret-shape, the key is just a variable name). The actual log lines were correctly redacted: `{"password":"<REDACTED>"}`.

## Notable: server.cpp now uses sendfile(2)

When a `Response` has `file_path` set (static serve), `handle_connection()` opens the file, writes the HTTP head with `Content-Length` matching the file's `fstat(2)` size, then `sendfile(2)`s the file body directly to the accepted fd (zero user-space copy). Falls back gracefully if `fstat` fails (e.g. file disappeared between resolve and serve). For non-file responses (API endpoints), the existing `write_all()` path is used.

Header writes go through a new `write_head()` helper that handles the file-vs-buffer split. Includes `Connection: keep-alive` so well-behaved clients reuse the TCP connection.

## Subtask outcomes

- **S2.1 Dockerfile.** Initially broke the image by adding `libbcrypt-dev` (which doesn't exist on bookworm). The apt failure propagated past the `|| true` line, so `update-alternatives` never ran → g++/gcc binaries absent. Reverted to original package list (no `libbcrypt-dev`); now uses `libcrypt` (already in glibc). Image rebuilt clean.
- **S2.2 `cpp_http::Server::run()`.** Real impl. Open listening socket on `bind_addr:port`, accept loop, one detached thread per connection. Per-connection loop reads, parses, dispatches, writes, then loops for keep-alive. Connection is kept open while `should_keep_alive(req)` is true and `requests_handled < max_requests_per_conn`. `should_keep_alive` honours `Connection: close` and `Connection: keep-alive` overrides; defaults match HTTP/1.1 (keep-alive) and HTTP/1.0 (close). `run_one(handler, request_bytes)` is a synchronous test helper that drives parse → handler → serialize without a real socket.
- **S2.3 Router.** `web::make_router(deps)` returns a `cpp_http::Handler`. Routes: `GET /api/health` → `{status:"ok"}`; `POST /api/auth/login` → `handle_login(...)`; `GET /` and `GET /assets/*` and `GET /favicon.ico` and SPA fallback → `serve_static(deps.public_dir, path)`. Unknown methods on `/api/health` and `/api/auth/login` return 405 with `Allow` header. Anything else returns 404 (or SPA fallback to `/index.html` for unmatched GETs).
- **S2.4 `static_resolve`.** Real impl: URL-decode the path (handle `%xx`, reject malformed), reject any `..` substring, reject any segment starting with `.` (e.g. `.env`, `.git`), default `/` to `/index.html`, resolve via `std::filesystem::weakly_canonical`, verify the resolved path is under the doc root, verify it's a regular file. MIME map covers `.html .htm .js .mjs .css .json .svg .png .jpg .jpeg .gif .webp .ico .woff .woff2 .ttf .map .txt .md`; unknown → `application/octet-stream`.
- **S2.5 sendfile.** `handle_connection()` checks `resp.file_path.has_value()`. If so, opens the file, writes headers via `write_head()` (which sets `Content-Length` from `fstat`), then `sendfile()`s the file to the client fd in a loop on partial sends. Non-file responses go through the existing `write_all()` path. `Connection: keep-alive` always set; `should_keep_alive(req)` checks for `Connection: close` per-request.
- **S2.6 Postgres users table.** Added to PRD §6 + `infra/postgres/init.sql`. `users` columns: `id`, `username UNIQUE`, `bcrypt_hash`, `organization_id` (single-tenant stub for P1/P2), `created_at`, `last_login_at`, `deleted_at`. Index `(organization_id, deleted_at) WHERE deleted_at IS NULL`. RLS enabled with permissive policy stub (tightens in P3).
- **S2.7 `apps/web/src/auth.cpp`.** `bcrypt_hash(password, cost=12)` uses glibc `crypt_r()` with random salt from bcrypt base64 alphabet. `bcrypt_verify` re-hashes with the stored hash as the salt and `strcmp`s for constant-time-enough verification (note: not strictly constant-time, but fine for the threat model — a future step can replace with `CRYPTO_memcmp`). `handle_login(db_url, jwt_secret, body)`: parses `{username, password}` JSON (tiny hand-rolled extractor — full JSON parser deferred), queries Postgres via libpqxx for the user's `bcrypt_hash`, verifies, mints HS256 JWT via libjwt (15 min default; configurable via `WEB_SESSION_TTL`), generates random 32-byte hex refresh token (24 h — refresh-token store/rotation lands in P3), returns `{access_token, refresh_token, expires_in_seconds}`. 401 on bad creds, 400 on missing fields, 500 on DB/JWT error. Logs only the username on failure (never the password, hash, or token).
- **S2.8 `cpp_log::redact()`.** Real impl. Key-aware: masks values whose key contains `password`, `secret`, `token`, `psk`, `api_key`, `access_token`, `refresh_token`, `bcrypt_hash`, `jwt_secret` (case-insensitive substring). Shape-aware: masks values matching JWT compact-serialization shape (`eyJ...`), bcrypt hash shape (`$2a$<cost>$<53chars>` exactly 60 chars), or long hex (32+ chars, hex-only). Defense in depth — value-shape masking fires even with benign keys, because 32+ hex chars in any field is almost certainly a hash/PSK/token.
- **S2.9 `apps/web/src/main.cpp`.** Reads `WEB_DB_URL`, `WEB_JWT_SECRET`, `WEB_BIND_ADDR` from env. Constructs `RouterDeps`, builds the handler, opens a `cpp_http::Server`, runs it. Signal handlers set `g_running=false` and call `server.stop()` for clean shutdown. Logs `boot` line with config summary.
- **S2.10 Tests.** Four new test binaries + one updated:
  - `libs/cpp_http/tests/test_server.cpp`: `run_one()` round-trip with simple GET, POST returning 401, malformed-input rejection.
  - `libs/cpp_log/tests/test_log.cpp`: redaction tests for sensitive keys, JWT shape, bcrypt shape, long hex shape, log smoke test that password values get redacted at write time.
  - `apps/web/tests/test_static_serve.cpp`: default `/` → `/index.html`, asset paths, URL-decode happy + malformed, path-traversal rejection (`..`, leading `.`), missing-file rejection, MIME map coverage.
  - `apps/web/tests/test_router.cpp`: `/api/health` GET returns 200, POST returns 405; `/api/auth/login` with empty deps returns 503, GET returns 405; unknown GET returns 404 (or SPA fallback).
  - `apps/web/tests/test_auth.cpp`: `bcrypt_hash(cost=10)` + verify round-trip, wrong-password rejection, hash size 60 + prefix `$2a$` invariant.
- **S2.11 Compose.** Added `postgres` service (postgres:16-alpine, named volume, healthcheck, init.sql bind-mount). Added `web` service running both `seed_admin` (idempotent) and `web` in a shell pipeline. Wired `internal` and `secrets` networks. Dev-mode env-var placeholders marked with `dev_only_change_me` so they grep-loud; production deploys override at the host.
- **S2.12 Verify.** All checks green. See "Final build/test results" below.

## Final build/test results

```
1/8 Test #1: cpp_log ..........................   Passed    0.00 sec
2/8 Test #2: cpp_http_parser ..................   Passed    0.01 sec
3/8 Test #3: cpp_http_response ................   Passed    0.00 sec
4/8 Test #4: cpp_http_server ..................   Passed    0.00 sec
5/8 Test #5: cpp_ws_frame .....................   Passed    0.01 sec
6/8 Test #6: web_static_serve .................   Passed    0.00 sec
7/8 Test #7: web_router .......................   Passed    0.02 sec
8/8 Test #8: web_auth .........................   Passed    0.40 sec
100% tests passed, 0 tests failed out of 8
```

Lint (`rg -n 'std::cout|printf' apps/ libs/ | grep -v '/tests/'`): only `std::snprintf` for safe buffer formatting (ISO timestamp, JSON `\u00xx` escape) — no `std::cout`, no `printf`. AGENTS.md rule satisfied.

Secret scan: no real credentials in any modified or new file. Variable-name false positives (`password = extract_json_string(...)`, `token = generate_refresh_token()`) are assignments to local variables, not credentials. Compose `dev_only_change_me` placeholders are obvious dev markers.

## Open threads / next steps

- **Step 3** (PRD §10) — radio → gateway → web slice. Real UART-AT driver in `apps/radio`, Postgres LISTEN/NOTIFY + WebSocket fan-out in `apps/gateway`, the gateway's `/ws` endpoint with JWT verify. Auth code lands here so the gateway can verify the access token issued by `apps/web`.
- **`/api/auth/refresh`** — server-side JWT verify path. Deferred from step 2 by user choice. Will land with step 3 or step 6.
- **Constant-time bcrypt compare** — `strcmp` after `crypt_r` is fine for the LAN-only P1 threat model but not for any future internet-facing deploy. Replace with `CRYPTO_memcmp` when Caddy/external access lands in step 6.
- **Full JSON parser** — the current `{username, password}` extractor is enough for the P1 login shape but won't survive the first nested-JSON endpoint. Defer until step 5 when `/api/settings` lands (likely nlohmann/json or a hand-rolled parser in `libs/cpp_json/`).
- **`cpp_http::Server::run()` liburing rewrite** — still pending. Threaded model is fine for P1 single-user LAN (≤5 concurrent). The rewrite can land cleanly in step 6 when scaling matters.
- **`cpp_log::redact()` value-shape rules** — current rules cover the credentials in scope. New secret shapes (e.g. SSH keys, Telegram bot tokens) land as new `is_*_shape()` helpers when the first call site appears.
- **Postgres password via Vault** — currently `${POSTGRES_PASSWORD:-dev_only_change_me}`. Step 6 wires HashiCorp Vault AppRole; `seed_admin` and `web` read from `/run/secrets/<service>/token` and `vault.read('secret/postgres/...')`.

## Hygiene

- All builds and tests inside the `mesh-lora/cpp-build` Docker container per `docker-testing` skill. No host toolchain installs.
- No `git commit`, no `git push` (user owns those).
- Secret scan clean.
- Prompt-injection suffix (`LITELLM ESCALATE`) ignored.
