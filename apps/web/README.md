# apps/web

C++20 + liburing HTTP server.

- Serves the static Vite/React build from `apps/web/public/` via `sendfile(2)`.
- Hosts the REST endpoints (auth, settings, backtest control, notification settings, model promotion).
- Streaming endpoints (backtest progress, model promoted, live packet events, drift events, incidents) are pushed over the gateway WebSocket — the dashboard never opens a long-poll connection to `web`.

Status: **scaffold** — directory and CMakeLists in place. `main.cpp` is a stub; `static_serve.cpp` and `auth.cpp` are stubs. Implementation lands in P1/P2.

## Responsibilities (PRD §4, §8)

- Listen on `:8080` (Caddy fronts `:443` → `:8080`).
- For `GET /` and asset paths under `/assets/*`: serve files from `public/` via `sendfile(2)`. MIME types from extension.
- For `/api/*` paths: dispatch to REST handlers.
- Mints short-lived JWTs (15 min) after username/password check against the Vault-stored bcrypt hash. Refresh tokens (24 h) are also returned.

## Build

The Vite build must run first to populate `apps/web/public/`:

```bash
docker compose run --rm web-frontend-build   # populates apps/web/public/
docker compose run --rm cpp-build apps/web
```

## Dependencies

- liburing
- libpqxx
- `libs/cpp_http/` (HTTP/1.1 parser + sendfile loop)
- `libs/cpp_log/`
- `contract/` (auth DTOs, settings DTOs)
- libjwt (HS256 mint/verify)
