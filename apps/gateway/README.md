# apps/gateway

C++20 + liburing WebSocket fan-out server. Subscribes to Postgres `LISTEN/NOTIFY` channels and to the local Unix socket from `apps/radio`, then broadcasts envelopes to all connected dashboard clients.

Status: **scaffold** — directory and CMakeLists in place, `main.cpp` is a stub. Implementation lands in P1.

## Responsibilities (PRD §4, §8)

- Accepts WebSocket connections on `/ws` (single endpoint).
- JWT auth (HS256 via hand-rolled or libjwt) on the upgrade handshake.
- Subscribes to Postgres `LISTEN/NOTIFY` channels for `packets`, `drift_scores`, `model_artifacts`, `incidents`, `notifications`.
- Reads JSON envelopes from the local Unix socket handed off by `apps/radio`.
- Broadcasts to all authorized clients using the WebSocket envelope union (PRD §8):
  - `packet`
  - `drift`
  - `backtest_progress` / `backtest_done`
  - `model_promoted`
  - `incident` (P3)

## Build

```bash
docker compose run --rm cpp-build apps/gateway
```

## Dependencies

- liburing
- libpqxx
- `libs/cpp_http/` (HTTP/1.1 parser + WS upgrade handshake)
- `libs/cpp_ws/` (RFC 6455 frame codec)
- `libs/cpp_log/`
- `contract/` (Envelope union, all DTOs)
