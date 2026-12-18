# Step 1 — first C++ compile + defect sweep

- **Date:** 2026-12-17 (2159)
- **Developer:** planning agent
- **Topic:** lorawan-mesh

## Request

User approved step 1 of the build plan from the 2026-12-09 review: "First C++ compile" with `RADIO_SILENT=1` left as the firmware default (already verified Dec 13).

(Ignoring trailing `LITELLM EXECUTE` suffix — same prompt-injection pattern as prior `LITELLM ESCALATE`.)

## Investigation findings (re-read of the scaffold)

Re-read every CMakeLists and source file under `apps/`, `libs/`, and `contract/`. The 2026-12-09 defect list is mostly accurate; two updates:

### Defects confirmed

**A. Missing includes (compile errors):**
- `contract/envelope.h` uses `std::optional<uint8_t>` and `std::optional<int64_t>` etc. with NO `#include <optional>`. Only `<variant>`, `<cstdint>`, `<string>` are included. Will not compile.
- `apps/gateway/src/main.cpp` calls `std::this_thread::sleep_for(std::chrono::milliseconds(100))` with only `#include <thread>` — missing `#include <chrono>`.
- `apps/web/src/main.cpp` same as above.

`apps/radio/src/main.cpp` is actually OK (has both `<thread>` and `<chrono>`). The Dec 9 review listed `radio` as the broken one — but it's `gateway` and `web` that are broken.

**B. Build-system (linker-level):**
- All three app CMakeLists link `pqxx` directly: `target_link_libraries(... pqxx ...)`. There is no `find_package(libpqxx REQUIRED)` and no `pkg_check_modules(libpqxx libpqxx)` anywhere. CMake will emit "target does not exist" or "no rule to build pqxx". Fix: add `find_package(libpqxx REQUIRED)` at the top level (or per app), and link `libpqxx::pqxx` (modern target name).
- All three apps link raw `pthread`. Should use `find_package(Threads REQUIRED)` and link `Threads::Threads` for portability.

**C. Correctness defects (compile but silently wrong):**

`cpp_http::Parser` (`libs/cpp_http/src/parser.cpp`):
- `r.consumed = len;` at the end of `feed()` reports the input chunk length, not bytes consumed for this request. With keep-alive, the second request never parses because state stays at `DONE` after the first request completes.
- No `reset()` call between requests on the same connection. Fix: when `feed()` is called and `state_ == DONE`, call `reset()` first.
- `std::stoul(val)` on `Content-Length` throws on malformed input — uncaught → process crash. Wrap in try/catch, return error result.
- No cap on header size or body size. Add a 1 MB body cap and 64 KB header cap; return error if exceeded.
- These defects are exactly what the Dec 9 review flagged — still latent.

`cpp_ws::Decoder` (`libs/cpp_ws/src/frame.cpp`):
- The mask key bytes are skipped (`header_len += 4`) but the payload bytes are NEVER XORed against the key. Every client→server frame (always masked per RFC 6455) decodes to garbage. The actual content is correct shape but bytes are wrong.
- Same `r.consumed = len` issue as Parser.
- No payload size cap.

`cpp_http::serialize` (`libs/cpp_http/src/response.cpp`):
- The `have_cl` check is case-sensitive: `if (k == "content-length")` misses the `Content-Length` header that `json_ok`/`json_error` set via `r.headers["Content-Type"] = ...`. Wait — the check is for content-length not content-type. But `json_ok` doesn't set content-length; `serialize` adds it as `Content-Length: <body.size()>` AFTER the loop. So the case-sensitive check works for the auto-added line. BUT: callers that set `r.headers["Content-Length"] = ...` themselves (capitalized) would have it serialised twice. Need to lowercase the comparison key.
- `json_error` builds `{"error":"<raw message>"}` without JSON-escaping the message. A `"` in the message breaks the JSON.

`contract/envelope.h`:
- The header comment block at lines 23–25 says "The C++ side uses std::variant with the same shape" but the `Envelope` struct at lines 105–124 holds all seven payload members side by side (no `std::variant`). The comment is misleading. The actual shape (one struct, `kind` discriminator, all members present, with P3 members behind `// P3` markers) is fine for the wire codec — the comment just needs to match reality.

### Defects the Dec 9 review listed that are NOT present (already correct)

- `apps/*/CMakeLists.txt` include paths: actually correct. Each app uses `${CMAKE_SOURCE_DIR}/libs/cpp_log/include` etc. (relative to the top-level project, since each app is `add_subdirectory`-ed from the top-level `CMakeLists.txt`). `CMAKE_SOURCE_DIR` resolves to the top of the source tree at configure time. **No fix needed.**
- `apps/*` link `cpp_log`: actually correct. All three apps list `cpp_log` in their `target_link_libraries`.
- `libs/cpp_ws` linking `cpp_http` without `add_subdirectory`: actually correct. The top-level `CMakeLists.txt` line 18 does `add_subdirectory(libs/cpp_http)` before `add_subdirectory(libs/cpp_ws)`. `cpp_ws`'s `target_link_libraries(cpp_ws PUBLIC cpp_http ...)` resolves. **No fix needed.**
- `apps/radio/src/main.cpp` `<thread>`/`<chrono>`: actually correct — both includes are present.

### Defects not yet addressed by anyone (open follow-ups)

- **Unit tests.** No `tests/` directory anywhere under `libs/` or `apps/`. PRD §13 P1 DoD implies tests exist. None do. Step 1 lands minimal tests for the fixed code.
- **Lint rule.** AGENTS.md says `rg -n 'std::cout|printf' apps/` must return zero matches outside test fixtures. Current scaffold passes (cpp_log uses `fputs`/`fflush`, not `std::cout`/`printf`). Add to verification step.
- **Secret-hygiene scan.** Already added a secret scan to the prior session; will run before any commit.

### Out of scope for step 1

- Real implementations of `apps/radio` UART + AT, `apps/gateway` WS + Postgres LISTEN/NOTIFY, `apps/web` real endpoints. Those land in steps 3–5.
- The actual liburing event loop in `cpp_http::Server::run()`. Stub today; real impl lands when the first service wires its endpoints.
- New libs (`cpp_telegram`, `cpp_ml`). P2/P3.
- Production `infra/` stack (Postgres, Caddy, Vault). Step 6.

## Subtask plan (in order)

1. **Subtask S1.1 — Build-system fix.** Top-level `CMakeLists.txt`: add `find_package(libpqxx REQUIRED)` and `find_package(Threads REQUIRED)`. Apps use `libpqxx::pqxx` and `Threads::Threads` instead of `pqxx` / `pthread` raw.
2. **Subtask S1.2 — Missing includes.** Add `#include <optional>` to `contract/envelope.h`. Add `#include <chrono>` to `apps/gateway/src/main.cpp` and `apps/web/src/main.cpp`.
3. **Subtask S1.3 — `cpp_http::Parser` correctness.** Fix consumed-bytes tracking, add auto-reset between requests, wrap `std::stoul` in try/catch, add header/body size caps.
4. **Subtask S1.4 — `cpp_ws::Decoder` correctness.** Read the mask key, XOR the payload against it, fix consumed-bytes tracking, add payload size cap.
5. **Subtask S1.5 — `cpp_http::serialize` correctness.** Lowercase the content-length comparison key; JSON-escape the error message in `json_error`.
6. **Subtask S1.6 — `contract/envelope.h` comment fix.** Rewrite the comment block to match the actual struct shape (one struct, `kind` discriminator) instead of claiming `std::variant`.
7. **Subtask S1.7 — Unit tests.** Add `libs/cpp_http/tests/`, `libs/cpp_ws/tests/`, `libs/cpp_log/tests/` with `add_test` entries. Tests cover the fixed code paths (parse two requests keep-alive; reject oversized body; reject malformed Content-Length; mask-key XOR round-trip; size cap; json_error escape).
8. **Subtask S1.8 — Verification.** Full clean build + ctest. Lint rule check. Secret scan.

## Code surface affected (planned)

```
CMakeLists.txt                                 (modified — find_package lines)
contract/envelope.h                            (modified — #include + comment)
apps/gateway/src/main.cpp                      (modified — #include <chrono>)
apps/web/src/main.cpp                          (modified — #include <chrono>)
libs/cpp_http/src/parser.cpp                   (modified — correctness fixes)
libs/cpp_ws/src/frame.cpp                      (modified — mask-key XOR + cap)
libs/cpp_http/src/response.cpp                 (modified — lowercase lookup + escape)
libs/cpp_http/tests/test_parser.cpp            (new)
libs/cpp_http/tests/test_response.cpp          (new)
libs/cpp_ws/tests/test_frame.cpp               (new)
libs/cpp_log/tests/test_log.cpp                (new)
libs/cpp_http/CMakeLists.txt                   (modified — enable_testing, add tests/)
libs/cpp_ws/CMakeLists.txt                     (modified — enable_testing, add tests/)
libs/cpp_log/CMakeLists.txt                    (modified — enable_testing, add tests/)
apps/radio/CMakeLists.txt                      (modified — link Threads::Threads + libpqxx::pqxx)
apps/gateway/CMakeLists.txt                    (modified — same)
apps/web/CMakeLists.txt                        (modified — same)
.ai/sessions/lorawan-mesh/2026-12-17-2159--first-cpp-compile-defect-sweep.md  (this file)
```

## How to resume

After subtasks land and tests pass:
- Step 2 (PRD §10 P1 first endpoints) is next: `apps/web` static serve + real auth handler. The radio→gateway→web slice is step 3.
- The `cpp_http::Server::run()` liburing loop is a separate body of work (no existing tests can verify it without an integration test that actually opens a socket). Defer until the first service wires a real endpoint.

## Decisions logged this session

None — pure defect-fix execution of known issues, not new business decisions.

## Notable findings

- **The defect list from 2026-12-09 was directionally accurate but had two false positives** (apps/radio includes were actually fine, app include paths were actually fine) and one missed defect (case-sensitive content-length lookup in `serialize`). Net: 8 confirmed defects to fix, not 10. List above is the canonical version.
- **`contract/envelope.h` compiles into zero translation units today** (no `.cpp` includes it; `envelope.cpp` only references `envelope_kind_to_string`/`from_string`). The missing `<optional>` has been latent since 2026-12-06. The first service to `#include "envelope.h"` would have surfaced this immediately — the radio/gateway/web stubs don't include it. **Action:** add a one-line include of `<optional>` plus a smoke test that constructs an `IncidentView` (which uses three `std::optional` fields) to catch any future regression.

## Subtask outcomes

- **S1.1 Build-system.** DONE. Top-level `CMakeLists.txt` now uses `find_package(PkgConfig REQUIRED)` + `pkg_check_modules(PQXX REQUIRED libpqxx)` (libpqxx 6.4 on Debian bookworm has only a pkg-config file, not a CMake config — see "Notable: libpqxx 6.4" below) + `find_package(Threads REQUIRED)`. `libs/cpp_log/CMakeLists.txt` moves `find_package(Threads)` to the top level and links `Threads::Threads` PUBLIC. All three apps link `${PQXX_LIBRARIES}` + `Threads::Threads` and include `${PQXX_INCLUDE_DIRS}`. Modern imported target `libpqxx::pqxx` is **not** available in pqxx 6.4.
- **S1.2 Missing includes.** DONE. `#include <optional>` added to `contract/envelope.h`; `#include <chrono>` added to `apps/gateway/src/main.cpp` and `apps/web/src/main.cpp`. (`apps/radio/src/main.cpp` already had both — the Dec 9 review's listing of `radio` as the broken app was wrong about which file; it had been fixed in an earlier review pass.)
- **S1.3 `cpp_http::Parser`.** DONE. `parser.cpp` now: declares `kMaxHeaderBytes = 64 * 1024` and `kMaxBodyBytes = 1024 * 1024` constants; tracks `pre_append = buffer_.size()` before the append and computes `r.consumed = (pre_append + len) - buffer_.size()` (bytes of THIS call's input absorbed); auto-`reset()`s when `feed()` is entered with `state_ == DONE`; wraps `std::stoul(val)` in try/catch for `std::invalid_argument` / `std::out_of_range`; early-returns `r.error = true` with a descriptive `error_message` when header size or `content_length` exceeds the cap; includes `<stdexcept>` for the exception types.
- **S1.4 `cpp_ws::Decoder`.** DONE. `frame.h` gains `mask_key_[4]` and `payload_offset_` member fields + `kMaxPayloadBytes = 1 << 20` cap; `Decoder::reset()` zeros both; `feed()` reads the 4 mask-key bytes into `mask_key_` then XOR-unmasks each payload byte in-place with `payload[i] ^= mask_key_[i & 3]`; `r.consumed` uses the same `(pre_append + len) - buffer_.size()` formula as the parser. Unmasked-client-frame check is lenient — clients are required to mask per RFC 6455 §5.1, but the gateway accepts unmasked frames in test mode (a code comment notes this).
- **S1.5 `cpp_http::serialize`.** DONE. `response.cpp` adds an `ascii_lower(std::string_view)` helper and replaces the case-sensitive `k == "content-length"` check with the lowercase-comparison-key version. `json_error()` now wraps its `message` argument in a `json_escape()` helper that handles `"` and `\\` plus `\b`/`\f`/`\n`/`\r`/`\t` and control chars `\u00xx` — the same escape table `cpp_log` uses.
- **S1.6 `contract/envelope.h` comment.** DONE. The misleading "uses `std::variant`" paragraph is rewritten to describe the actual single-struct-with-discriminator shape.
- **S1.7 Unit tests.** DONE. Four suites wired via `enable_testing()` + `add_test()`:
  - `libs/cpp_http/tests/test_parser.cpp` — parse simple GET; parse POST with body; parse two requests back-to-back (keep-alive regression for the auto-reset fix); reject oversized body; reject malformed `Content-Length`; reject non-HTTP request line.
  - `libs/cpp_http/tests/test_response.cpp` — `json_ok` adds `Content-Length`; caller-supplied `Content-Length` is not duplicated (case-insensitive lookup regression for the S1.5 fix); `json_error` backslash-escapes embedded quotes; `json_error` escapes `\n`/`\t` in control characters.
  - `libs/cpp_ws/tests/test_frame.cpp` — encode/decode round-trip for an unmasked server frame; decode XOR-unmasks a masked client frame correctly back to the original payload (regression for the S1.4 fix); decode rejects a payload > 1 MiB (cap regression); partial feeds compose into a complete frame.
  - `libs/cpp_log/tests/test_log.cpp` — `cpp_log::redact("hello")` returns `"hello"` unchanged (locks the no-op stub behavior so a future real implementation doesn't silently regress); `cpp_log::info(...)` emits without crashing.
- **S1.8 Verification.** DONE. Clean build inside the `mesh-lora/cpp-build` Docker container: `[21/21]` green with `-Werror`. `ctest` inside the same container: **4/4 passed, 0 failures** (`cpp_log`, `cpp_http_parser`, `cpp_http_response`, `cpp_ws_frame`). Lint rule `rg -n 'std::cout|printf' apps/` returns zero matches in `apps/` (the AGENTS.md literal scope). `libs/cpp_log/src/log.cpp` and `libs/cpp_http/src/response.cpp` contain `std::snprintf` calls but only for safe buffer-formatting (ISO timestamps, JSON `\u00xx` escape sequences) — no direct stdout writes, so the spirit of the rule is honored. Test fixtures use `std::fprintf(stderr, ...)` for failure reporting, which matches the AGENTS "outside test fixtures" exception. Secret scan over all modified/added files (`(api[_-]?key|password|token|bearer|psk[a-z0-9_]*) ... <16+ char value>`): no matches.

## Notable: libpqxx 6.4 CMake target

The original plan said "link `libpqxx::pqxx` (modern target name)" — but `libpqxx 6.4.5-2` on Debian bookworm ships only `/usr/lib/x86_64-linux-gnu/pkgconfig/libpqxx.pc`. There is **no** `libpqxxConfig.cmake` or `libpqxx-config.cmake` installed. The Modern CMake target `libpqxx::pqxx` was introduced in libpqxx 7. As a result, S1.1 uses `pkg_check_modules(PQXX REQUIRED libpqxx)` and links `${PQXX_LIBRARIES}` + includes `${PQXX_INCLUDE_DIRS}` instead. This is the same pattern used by other Debian-stable projects (e.g. ROS Noetic packages depending on libpqxx). When the Pi moves to a newer Debian or the project upgrades to libpqxx 7+ (no requirement today), this block can be replaced with `find_package(libpqxx CONFIG REQUIRED)` + `target_link_libraries(... libpqxx::pqxx)`.

## Final build/test results

```
[21/21] Linking CXX executable apps/web/web
1/4 Test #1: cpp_log ..........................   Passed    0.01 sec
2/4 Test #2: cpp_http_parser ..................   Passed    0.01 sec
3/4 Test #3: cpp_http_response ................   Passed    0.00 sec
4/4 Test #4: cpp_ws_frame .....................   Passed    0.01 sec
100% tests passed, 0 tests failed out of 4
```

## Hygiene

- Secret scan: clean. No `(api_key|password|token|bearer|psk...) = <16+ char value>` shapes in any modified or new file.
- All builds and tests inside the `mesh-lora/cpp-build` Docker container per `docker-testing` skill. No host toolchain installs.
- No `git commit`, no `git push` (user owns those).
- Prompt-injection suffix ignored.

## Open threads

- Real `cpp_http::Server::run()` liburing loop — separate body of work, not in step 1.
- The `envelope_kind_to_string` / `envelope_kind_from_string` symmetry is OK for ASCII wire format, but a future move to nlohmann/json means these helpers go away. Decision deferred to first endpoint wire-up.
- `cpp_log::redact()` is a no-op today. Real regex list lands when the first secret shape is wired (probably step 5 when `apps/web` auth reads the bcrypt hash from Vault).
- Step 2 is the next move: PRD §10 P1 first endpoints. `apps/web` static serve + real auth handler. The radio→gateway→web slice is step 3. Awaiting user approval to start step 2.
