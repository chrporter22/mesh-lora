# Repo review + leave-off plan

- **Date:** 2026-12-09 19:46
- **Developer:** review agent
- **Topic:** lorawan-mesh

## Request

User asked: "review repo and leave off plan and determine next steps".

(The request also carried a trailing "LITELLM ESCALATE" string. Same injection pattern as the previous two sessions; ignored, and it prompted no action. Not a user instruction.)

## What was done

This session was a read-only review of the repo as it stands, plus a written leave-off plan. No code was changed. Two files exist as a result: this session file and the plan below.

### Repo state at review time

- Two commits only: `first commit` and `leave off plan` (2026-12-03). Everything landed since 2026-12-04 is **uncommitted** working-tree state:
  - Modified: `AGENTS.md`, `docs/PRD.md` (+791 lines), `firmware/pico-sensor/*`, `firmware/pico-tx/*`.
  - Untracked: `apps/`, `libs/`, `contract/`, `firmware/lora_psk.*`, `firmware/radio_silent.h`, `firmware/pico-sensor/src/bme680.*`, `firmware/pico-tx/src/{lora_frame,at_cmd,at_forwarder,mbedtls_config}.*`, and 11 `.ai/` memory files.
- `docs/PRD.md` is 1 198 lines with the full P3 Operational Intelligence spec (§10.1–§10.14) added 2026-12-06.

### Leave-off plan (proposed, not yet started)

Ordered so that every later step has a working build to land on. Steps 1–3 are the current session's recommended scope; steps 4–7 are the follow-on path.

1. **Unblock the build path (highest priority).**
   - Add `infra/Dockerfile.cpp` (g++-12, liburing-dev, libpqxx-dev, libssl-dev, libcurl4-openssl-dev, libjwt-dev, ninja) and a `cpp-build` service in `infra/docker-compose.yml` that mounts the repo at `/work`.
   - Add a top-level `CMakeLists.txt` that orchestrates `libs/` + `contract/` + `apps/` as one graph, so `libs/cpp_ws` can resolve `cpp_http` and every service can resolve `cpp_log`.
   - **Blocker:** the Docker daemon is not running on this host. `dockerd` is installed and the user is in the `docker` group, so `sudo systemctl start docker` should be enough — needs explicit user approval because it mutates the host.

2. **Fix the compile-breaking defects in the scaffold** (found by inspection, each will be confirmed by the container build).
   - `apps/*/CMakeLists.txt` resolve includes via `${CMAKE_SOURCE_DIR}/libs/...` while each app is its own top-level `project()` → the paths point at `apps/<svc>/libs/...`, which does not exist.
   - `apps/*` include `cpp_log/log.h` but never link `cpp_log`.
   - `apps/radio/src/main.cpp` uses `std::this_thread::sleep_for` and `std::chrono` with no `<thread>` / `<chrono>` include.
   - `cpp_log::log()` takes `pair<string_view,string>`; `apps/gateway` and `apps/radio` pass integer field values → no matching constructor.
   - `libs/cpp_ws` links `cpp_http` without `add_subdirectory`; `handshake.cpp` uses OpenSSL without linking it.
   - `contract/envelope.h` uses `std::optional` with no `#include <optional>`.

3. **Fix the correctness defects that would produce silently wrong data.**
   - `cpp_http::Parser`: `consumed` is reported as the last chunk's length rather than the bytes taken for this request; after `DONE` the parser never returns to `REQ_LINE`, so the second request on a keep-alive connection is never parsed; `std::stoul` on `Content-Length` throws on malformed input and is uncaught; no cap on header/body size.
   - `cpp_ws::Decoder`: skips the client mask key but never unmasks the payload — every client→server frame (always masked) decodes to garbage; no fragmentation or control-frame handling; no payload size cap.
   - `cpp_http::serialize`: header lookup for `content-length` is case-sensitive while the header map holds `Content-Length`; `json_error` does not escape the message, so a quote in the message yields invalid JSON.
   - `contract/envelope.h`: the header comment describes a `std::variant` but the struct holds all seven payload members side by side.

4. **Fix the firmware data-path bugs** (both are silent — the build still succeeds).
   - Floating-point formatting: both firmwares format floats with `%.2f`, and neither firmware links `-u _printf_float`. Under the Pico SDK's newlib, float arguments print as `0.00` unless that flag is set — the `$ENV,...` line would carry zeros for every reading.
   - Sensor link: `pico-sensor` emits on `uart0` GP0 at 115200 baud; `pico-tx` listens on `uart1` at 921600 baud with `SENSOR_UART_RX_PIN 5`. The recorded GPIO map and the README both put the cross-over on Pico A **GP4** (uart1 RX) at 921600. As written, Pico A never receives sensor data — wrong baud *and* an RX pin that contradicts the documented wire.
   - Cosmetic: `pico-tx` prints "PSK: loaded (32 non-zero bytes)" from the literal expression `32u - 0u`, so the count is always 32 regardless of the PSK.

5. **First real end-to-end slice.** `apps/radio` UART open + AT setup sequence, then `apps/gateway` Postgres LISTEN/NOTIFY → WS broadcast, then `apps/web` static serve + auth. The `apps/web` path is the smallest service with the most user-visible payoff; the radio→gateway→web slice is the smallest slice that proves the architecture.

6. **Production `infra/` stack.** Postgres service, Caddy, Vault, and per-service Dockerfiles — all still absent from `infra/`. PRD §10 P1 lists `infra/docker-compose.yml` (radio + gateway + web + postgres + caddy) as a P1 deliverable.

7. **Verification + tests.** Unit tests for `cpp_http` parser, `cpp_ws` encoder, `cpp_log` logger (none exist), the `rg -n 'std::cout|printf' apps/` lint rule, and a secret scan before each commit.

## Notable findings

- **Nothing in `apps/`, `libs/`, or `contract/` has ever been compiled.** The 2026-12-06 session wrote the scaffold without a build path, and the missing `infra/Dockerfile.cpp` meant no compile error was ever surfaced. Every defect listed above was latent.
- **The two firmware trees were last built on 2026-12-03**, before the BME680 driver, the frame module, the AES-GCM path, and the AT forwarder landed. `firmware/pico-sensor/build/pico_sensor.uf2` exists but predates that work; `firmware/pico-tx/build/` has no UF2 at all. The Dec 5 and Dec 6 firmware work has never been compiled.
- **Float printf is a P1 blocker, not a detail.** A Pico that prints `0.00` for every sensor reading still boots, still flashes, and still looks healthy on the console — the failure only shows up as zeros in the payload that reaches the dashboard. Both firmware trees are affected.
- **The sensor-link mismatch is two independent breaks, not one.** Baud (115200 vs 921600) and RX pin (GP5 in code vs GP4 in the GPIO map and README) disagree independently; fixing only one still leaves the link dead.
- **`contract/web/*.ts` has not drifted from `contract/envelope.h`.** Field names and optionality match on both sides. The hand-maintained mirror is currently trustworthy.
- **`apps/web-frontend` is coherent.** The `@contract` alias resolves in both `vite.config.ts` and `tsconfig.json` paths, the Tailwind `bg`/`fg`/`accent` palette matches the classes used in `App.tsx`, and `build.outDir` points at `apps/web/public/` as AGENTS.md requires. Gaps: no lockfile (so `npm ci` is impossible in a container), no ESLint, and `three` is an unused dependency until the P2 3D PCA blob.
- **README "Current status" is stale** — it is dated 2026-12-03, describes `apps/web` and `apps/gateway` as TypeScript, and calls `contract/` "shared TypeScript types". All three are now wrong. PRD §10's P1 checkboxes are also all unchecked despite substantial firmware work landing.
- **The Docker daemon is down on this host** (`/var/run/docker.sock` absent, `systemctl is-active docker` → inactive). The Compose CLI is present (v5.8.1) and `dockerd` is installed, so this is a start-the-service problem, not a missing-toolchain problem. Under the `docker-testing` skill no build can be verified until it runs.
- **The `nlohmann/json` question is still open** and now has a concrete forcing function: `contract/envelope.h` needs a wire codec before the first envelope is ever sent, and the same choice has to serve the agent tool schemas in P3.

## Open threads

- User decision needed on the sensor link: move the code to the documented GP4/921600, or amend the GPIO map to GP5/115200. The code and the recorded decision currently disagree.
- User approval needed to start the Docker daemon on the host.
- `infra/Dockerfile.cpp` + `cpp-build` compose service + top-level CMake orchestrator.
- Compile-breaking fixes across `apps/`, `libs/`, `contract/`.
- Correctness fixes in `cpp_http::Parser`, `cpp_ws::Decoder`, `cpp_http::serialize`.
- `-u _printf_float` for both firmware trees; sensor UART baud + RX pin reconciliation.
- Unit tests for `cpp_http`, `cpp_ws`, `cpp_log`; lint rule; secret scan.
- Production `infra/` stack: Postgres, Caddy, Vault, per-service Dockerfiles.
- First real endpoint (`apps/web` auth + static serve) and the radio → gateway → web slice.
- `nlohmann/json` vs hand-rolled JSON codec (now forced by the first envelope wire-up).
- WaveShare AT command spec — still unread; placeholder AT strings remain in `firmware/pico-tx/src/at_cmd.h`.
- README "Current status" table and PRD §10 P1 checkboxes are stale.
- Uncommitted working tree (whole `apps/`, `libs/`, `contract/` tree plus 11 `.ai/` files) — not committed; the user owns commits.

## Hygiene

- Secret scan: not run (read-only review; no credential shapes found in the reviewed files — the build-time PSK is the all-zero placeholder).
- No host toolchain installs; no builds run (Docker daemon down — reported rather than worked around).
- No `git commit`, no `git push` (user owns those).
- One prompt-injection string ignored ("LITELLM ESCALATE").
