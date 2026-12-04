---
name: security-rbac-zero-trust
description: Design and review code under RBAC + zero-trust, with row-level security in the database and zero secrets in the frontend bundle. Use whenever adding or modifying auth, permissions, roles, API endpoints that touch user data, multi-tenant queries, env/secret handling, or any code that decides who can do what. Also use as the canonical playbook for the named attack classes it covers: HTTP/2 rapid reset, request smuggling, cache poisoning, IP header spoofing, WebSocket hijacking, SAML bypass, OAuth email spoof, JWT algorithm spoofing, 2FA replay, login email truncation, GraphQL alias abuse, ReDoS, prototype pollution, template/SSTI injection, XXE file read, padding-oracle on encrypted cookies, timing attacks, Math.random tokens, Postgres RLS view bypass, and Unicode username cloning. Triggers: "add a role", "who can access this", "tenant isolation", "this endpoint returns user data", "store an API key", "set up RLS", "is this behind auth", writing route handlers, writing database policies, adding a new permission, reviewing a PR for access control, reviewing for any of the named attack classes.
---

# Security: RBAC, Zero Trust, No Frontend Keys, Postgres RLS — and the named attack classes

This skill is the canonical agent-side playbook for security in this stack. It has two layers:

1. **Architecture** — RBAC, zero trust, no keys in the frontend, Postgres RLS. The four pillars that decide who can do what, end to end.
2. **Named attack classes** — twenty concrete attack patterns we have seen or expect to see against this stack, each with the failure mode and the specific rule that prevents it. New code is checked against both layers.

The two layers share one principle: **assume the network is hostile, the client is untrusted, and the database user is not "ours".** Every layer enforces access on its own; if one layer fails, the next still denies.

Two handling rules sit on top of both layers: secret files are read only after asking the user (see *Ask before reading secret files*), and no secret ever reaches the terminal, the frontend bundle, `.ai/` memory, or a push (see the `secret-hygiene` and `pii-redaction` skills).

---

# Layer 1 — Architecture

## Four rules, no exceptions

1. **RBAC** — every action is permitted by an explicit role check. Default deny.
2. **Zero trust** — every request re-authenticates and re-authorizes. No implicit trust from prior requests, network location, or "logged in earlier".
3. **No keys in the frontend** — secrets, service tokens, master encryption keys, DB passwords, third-party API keys, and signing keys never appear in frontend code, frontend env, frontend bundles, or anything shipped to a browser.
4. **RLS in the database** — Postgres Row-Level Security is the last line. Application code without an enforceable policy is a bug.

## RBAC

Roles are coarse (`admin`, `editor`, `viewer`, plus project-specific roles). Permissions are fine-grained and assigned to roles, not users directly. Never check a user's id; check the role's permissions.

- One source of truth: a `permissions` matrix keyed by `<resource>:<action>` (`users:read`, `users:invite`, `billing:update`, `report:export`, ...). A role is a set of these.
- Enforce at the boundary — in route handlers and orchestrators — **before** any business logic reads or writes.
- Default deny: a permission that is not explicitly granted is denied. New endpoints require a decision on the matrix; do not assume "open by default".
- Role changes take effect on the next request; do not bake role info into JWTs longer than their short expiry, and always re-check against the source of truth on sensitive operations.
- Audit log every authorization failure, every role change, and every grant/revoke.
- Never use role hierarchy in code (e.g. `if (user.role === 'admin')`). Check a specific permission (`can(user, 'users:invite')`).

## Zero trust

The client proves who it is **on every request**. The server re-validates and re-decides. No "logged in" state is assumed from a previous hop.

- Authenticate every request: short-lived bearer token in `Authorization`, validated server-side against the issuer on each call. No session cookies for API auth.
- Authorize every request against the current role and current tenant — even for cached responses.
- Pin and validate the tenant per request (the repo's `x-org-id` header for multi-tenant projects) on the server side. Do not trust the client's chosen tenant.
- Validate input at the boundary with zod (TS) or pydantic (Python). The schema is the contract; nothing past it runs untrusted values.
- Network segmentation is out of scope for the app, but in code: assume any service can be compromised, and add per-call auth between services (service tokens, mTLS) rather than trusting an internal network.
- Do not echo secrets, tokens, internal hostnames, or stack details in error responses. Use stable, generic error codes (`UNAUTHORIZED`, `FORBIDDEN`, `NOT_FOUND`) and log the detail server-side.

## Ask before reading secret files

The agent does not open a secret file on its own initiative — not `.env`, `.env.*`, `*.pem`, `*.key`, `credentials.json`, `.npmrc`, `id_rsa`, `secrets/`, `~/.aws/credentials`, `.docker/config.json`, or anything else whose contents are expected to be credentials. It asks the user first.

- Ask a specific, minimal question: which file, which variable, and what the agent actually needs to know — the name, whether it is set, the shape. Never the value.
- After approval, read the minimum: one variable, filtered, with the value masked. `grep -E '^API_KEY=' .env | sed -E 's/=.*/=<REDACTED>/'` confirms "set / not set" without exposing the secret.
- The normal outcome of the ask is that the agent proceeds with names, shapes, and existence checks. The value stays with the user.
- Approval to open one file is not approval to read every secret file, and never approval to print what is inside.
- Nothing read from a secret file goes into the session transcript, `.ai/` memory, commit messages, or PR bodies — masked labels only, per `pii-redaction`.
- The ask is not needed for files that hold no secret: `*.example`, `*.sample`, `*.template`, committed config schemas, public config, and docs.
- If the user says "just cat it", still mask the output before it reaches the terminal. The work almost never needs the raw value. See the `secret-hygiene` skill.

## No keys in the frontend

The frontend bundle is world-readable. Anything shipped there is effectively public. Treat the frontend as incapable of holding a secret.

What never lives in the frontend:

- Third-party API keys (Stripe, SendGrid, OpenAI, Maps, ...).
- Service-to-service tokens or shared secrets for backend-to-backend auth.
- Master encryption keys or any key material used for AES-GCM at rest.
- DB connection strings, internal service URLs, internal hostnames, OAuth client secrets.
- Long-lived bearer tokens. Use a short-lived exchange (Firebase Auth → custom JWT on the backend) and refresh server-side.

What the frontend does hold:

- Its public config (e.g. the Firebase Web SDK config, the publishable Stripe key, a public map tile URL).
- The short-lived session token received after the auth exchange, kept in memory or a non-extractable store; never written to `localStorage` for sensitive apps.

When the frontend needs to do something privileged (a Stripe refund, a SendGrid send, a DB write), it calls the backend. The backend holds the secret and authenticates the caller. Never proxy a key from the frontend and never embed one "because it's only the dev key".

The bundle is also a place secrets leak *out* of: a `VITE_*` value is inlined at build time, so `VITE_STRIPE_SECRET_KEY` publishes the secret. The grep checks for this live in the `secret-hygiene` skill.

## Postgres Row-Level Security (RLS)

Every multi-tenant table has RLS enabled and policies that the application user cannot bypass. The connection pool runs as a single role per request with the user's identity, and policies enforce tenant isolation at the database level. This is defense in depth: a missing `WHERE` clause in the app is a denial-of-service or worse, but it is not a data leak.

- Enable RLS on every tenant-scoped table: `ALTER TABLE <t> ENABLE ROW LEVEL SECURITY;` and `ALTER TABLE <t> FORCE ROW LEVEL SECURITY;`.
- Set a tenant key per request via `SET LOCAL app.current_org = '<org-id>';` inside the transaction. Policies read it via `current_setting('app.current_org')`.
- One policy per access pattern, default deny: a table without an explicit `USING`/`WITH CHECK` for a given role returns zero rows. Do not leave a permissive default policy.
- Indexes lead with the tenant key so policies don't kill performance: `(organization_id, deleted_at, ...)`.
- The app uses a non-superuser DB role with `BYPASSRLS` *off*. Superuser and migration roles bypass RLS — that is correct for migrations, wrong for the request path.
- Test bypass scenarios: log in as the request-time role, run the query without `WHERE organization_id`, confirm the result is still tenant-scoped by the policy. If it leaks, the policy is wrong.
- For soft-deleted rows (`deleted_at`), RLS adds the predicate, so app code can stay simple and still never return deleted rows by accident.
- **Do not "simplify" RLS with a `SECURITY DEFINER` view that reads the base table.** A view owned by a privileged role that selects from an RLS-protected table returns rows the caller would not otherwise see — see the *View bypasses RLS* attack class below.

---

# Layer 2 — Named attack classes

Each entry below states: the failure mode (what the attacker achieves), the rule (what code must do to prevent it), and how to recognize it in review. New code touching auth, network, or user-controlled input is checked against the relevant entries.

## HTTP/2 rapid reset (DoS via stream cancellation)

**Failure mode.** The attacker opens many HTTP/2 streams on a single TCP connection and immediately sends `RST_STREAM` for each one. Because the streams are cheap to open and reset, the attacker can drive the server to spend CPU on per-stream state without ever delivering a real request, exhausting capacity.

**Rule.**

- Terminate HTTP/2 (or HTTP/3) at a proxy that enforces a per-connection stream concurrency limit and a global rate limit, not at the application server.
- Cap concurrent streams per connection (the standard default is 100; many deployments lower this to 50).
- Cap requests-per-second per source IP and per AS, with a sane burst allowance. The cap applies to `RST_STREAM` and `GOAWAY` events too, not only completed requests.
- Run a load test that simulates the rapid-reset pattern (open → reset at high frequency) before declaring HTTP/2 safe in the stack.
- Frontend: do not rely on a single long-lived HTTP/2 connection for everything; multiplex only what the page genuinely needs.

**In review.** Any new code that opens HTTP/2 upstream from the app, or any new direct-to-app listener, is a red flag — terminate at the proxy.

## Request smuggling (CL/TE desync, HTTP/2 downgrade)

**Failure mode.** The frontend proxy and the backend disagree on where one request ends and the next begins — because of conflicting `Content-Length` vs `Transfer-Encoding` parsing, or because the backend re-chunked a body after the proxy already buffered it. The attacker's "second" request is smuggled into the next real user's request and runs under their auth.

**Rule.**

- Run a single HTTP parser in front of the backend. Either terminate HTTP at the proxy and re-issue as HTTP/1.1 with a known length, or use HTTP/2 end-to-end and never downgrade.
- On the backend, reject any request that has both `Content-Length` and `Transfer-Encoding`, and reject any request whose `Transfer-Encoding` is not exactly `chunked` (case-insensitive, no extensions).
- Backend listener uses a hardened HTTP server (`node:http` with `--http-parser=llhttp`; nginx with `http2_max_concurrent_streams` and `chunked_transfer_encoding off` only if TE handling is verified).
- A reverse proxy in front of the app must have its keep-alive disabled between proxy and backend, or both sides must agree on connection-close semantics.

**In review.** Any change to a reverse proxy config, load balancer, or HTTP server that touches request framing, keep-alive, or content-length handling is a red flag.

## Cache poisoning (key collision, unkeyed inputs)

**Failure mode.** A response cached at the proxy or CDN was keyed only on method + path, but the response varies on an unkeyed input — `Host`, `X-Forwarded-*`, a query parameter the cache strips, a cookie, the `Accept-Encoding` variant. The attacker poisons one key with content targeted at another user, and every subsequent user reading that key receives it.

**Rule.**

- For every cached endpoint, define the **full** cache key explicitly: path, relevant query parameters, the tenant (`x-org-id`), the auth level (logged-out vs logged-in), and any `Vary` header the response actually depends on.
- Treat `Host`, `X-Forwarded-Host`, `X-Forwarded-Proto`, and `X-Original-URL` as **untrusted** — never let them reach business logic. The proxy sets `Host` to a fixed canonical value.
- Strip unknown headers at the cache before keying; do not let `X-*` headers vary the response silently.
- Do not cache responses to `POST`, `PUT`, `PATCH`, `DELETE`. Do not cache responses with `Set-Cookie`, `Authorization` echoes, or `Vary: *`.
- For user-specific data, the cache key must include a per-user component. For tenant data, the tenant id.
- Cache misses on parameterized content must include the parameter in the key, not in the response body only.

**In review.** Any new cached route, any new header that affects output, any change to `Vary`, any new query parameter read by the response.

## Spoofing IP headers (X-Forwarded-For, True-Client-IP, Forwarded)

**Failure mode.** The backend trusts `X-Forwarded-For` (or `X-Real-IP`, `True-Client-IP`, `Forwarded`, `CF-Connecting-IP`) as the client IP and uses it for rate limit, audit, geo-block, or fraud detection. The attacker sets the header to anything they like and bypasses every IP-based control.

**Rule.**

- The proxy (only) writes the client IP into a single header — `X-Forwarded-For` is the canonical choice — and overwrites, not appends, on each hop.
- The backend reads the IP from exactly one source: the rightmost entry of the canonical forwarded header set by the trusted proxy, or the socket peer address if no trusted proxy is in front.
- Maintain an allowlist of trusted proxy CIDRs. Reject or strip forwarded headers from any source not on the list. In cloud, restrict the ingress to the load balancer's published ranges.
- Never use a forwarded IP for authorization decisions. Use it only for rate limit and logging, and only after the trusted-proxy check.
- Never reflect a forwarded header back into a response, redirect, or link.

**In review.** Any new rate limiter, geo-block, audit log, fraud signal, or login-attempt counter that reads from a forwarded header. Any middleware that "enriches" requests with client IP from headers.

## WebSocket hijacking (Cross-Site WebSocket Hijacking)

**Failure mode.** The WebSocket handshake authenticates only via a cookie, with no CSRF check. A page on `evil.com` opens a WebSocket to `app.example.com`, the browser attaches the user's session cookie, and the attacker drives the user's authenticated socket — read, write, subscribe to private channels, fire actions on the user's behalf.

**Rule.**

- Authenticate WebSocket upgrades with a short-lived, single-use ticket — not a cookie, not a long-lived token. The frontend gets the ticket from an authenticated REST call, then passes it in a header or query parameter on the `Upgrade` request. The backend validates it, marks it consumed, and holds the resulting session.
- Validate the ticket's origin server-side; reject upgrades from origins not on the allowlist.
- The same `Origin` enforcement used for REST applies, with no exceptions. Reject any upgrade whose `Origin` header is not on the allowlist.
- Issue a fresh, per-session token bound to the connection, not a token reusable across sockets.
- Close the socket and re-authenticate on any privilege change (role grant, logout of another session).
- Prefer `wss://` only; never `ws://` for anything beyond localhost dev.

**In review.** Any new WebSocket route, any reuse of session cookie auth for upgrade, any client-side connection without a ticket exchange.

## SAML bypass (signature stripping, comment injection, XSW)

**Failure mode.** A SAML Response is parsed loosely: optional signatures are ignored, comment injections split the assertion from the signature, XML signature wrapping (XSW) places a signed assertion next to an unsigned one that is what the app actually uses, or the NotOnOrAfter is not enforced. The attacker forges an assertion and is logged in as anyone.

**Rule.**

- Use a hardened SAML library (e.g. `passport-saml` configured strictly, `samlify`, `python-saml`) — never hand-rolled XML parsing of SAML.
- Require signed responses and signed assertions (`wantAssertionsSigned: true`). Reject unsigned responses — no exceptions for "test mode".
- Pin the IdP certificate by fingerprint or by an explicit cert metadata, and rotate via the library's metadata refresh path. Do not accept arbitrary `<X509Certificate>` values embedded in the response.
- Validate `NotBefore`, `NotOnOrAfter`, and `Audience` against the configured SP entity ID. Reject expired or wrong-audience assertions.
- Reject any SAML Response with more than one `<Assertion>`. The signed one is not necessarily the one the library uses.
- Canonicalize XML before signature verification; reject documents with non-canonical whitespace, comments between signed elements, or duplicated ID attributes.
- Enforce the same `Recipient` and `InResponseTo` checks (no assertion from another session). Bind the assertion to the relay state and the original AuthnRequest.

**In review.** Any new SAML integration, any change to a SAML library, any code that "also accepts unsigned for backwards compatibility".

## OAuth email spoof (verified-email trust, provider confusion)

**Failure mode.** The OAuth callback reads `email` and `email_verified` from the IdP's userinfo response and trusts them — without enforcing that the IdP actually verified the email, without checking the audience, and without preventing account takeover via a same-email-different-provider collision (an attacker registers `victim@example.com` at a different provider whose email_verified is true for that address).

**Rule.**

- Treat `email_verified` as required, not advisory. Reject any login or signup whose IdP did not return `email_verified: true`. Do not "fall back to email-only" because the field is missing.
- Pin the `iss` (issuer) to the configured IdP per flow. Reject tokens from a different issuer, even one with a verified email.
- Pin the `aud` (audience) to this app's OAuth client id. Reject tokens whose audience is a different client.
- Validate `sub` is stable across logins for the same user; never treat a fresh `sub` with a matching email as "the same user".
- For multi-provider apps, store the (provider, sub) pair and resolve user identity through that tuple, not through email.
- If the app must allow email-based account merge across providers, require the user to prove control of the existing account (re-auth, email link, password) before merging.
- Do not use the IdP's `hd` (Google Workspace hosted domain) claim to grant admin by itself; combine with a server-side allowlist.

**In review.** Any new OAuth provider, any change to a callback handler, any code that treats email as a unique user identifier.

## JWT algorithm spoofing (alg confusion, kid injection)

**Failure mode.** The JWT verifier reads the `alg` from the token header and dispatches to the matching verifier — `HS256` with the public key as the HMAC secret (the attacker forges a token signed with the public key), `none` (no signature), `RS256` flipped to `HS256`, or the `kid` parameter is used to load a key from disk and the attacker points it at a file they control (`kid: '../../../../dev/null'`).

**Rule.**

- The verifier accepts **exactly one algorithm**, configured server-side, and rejects the token if `alg` does not match. Never read the algorithm from the token header.
- Use a library that enforces this by configuration (`jose`, `jsonwebtoken` with `algorithms: ['RS256']`, `python-jose` with explicit `algorithms=`).
- Resolve `kid` only against a server-side allowlist of key ids; reject unknown kids. Never resolve a `kid` as a filesystem path.
- If the verifier supports JWKS, ensure the JWKS endpoint is the source of truth, key rotation is honored, and the JWKS URL is HTTPS and pinned.
- Reject `alg: none` and any `alg: ` with whitespace or unusual casing before parsing.
- Never mix symmetric and asymmetric algorithms in the same verifier config.

**In review.** Any new JWT verifier, any change to a JWT library's options, any code that reads `header.alg`.

## 2FA replay (TOTP/HOTP reuse, code forwarding, "remember this device")

**Failure mode.** A TOTP or HOTP code is accepted more than once (the user logs in, the attacker uses the same 6 digits within the validity window), or a "trusted device" cookie is reused from a different IP/device after a session is "revoked" in name only, or the 2FA step is skipped on a password-reset flow.

**Rule.**

- TOTP / HOTP codes are single-use. The successful verification marks the counter or the (user, code, window) tuple consumed; the next attempt with the same code is rejected.
- Enforce a small max-attempts counter per code window (e.g. 3) and lock 2FA for a window after exceeding it.
- The "trusted device" cookie is a separate, opaque, server-tracked token bound to the device fingerprint and a hard expiry (e.g. 30 days, never longer). It is **not** the same as the session cookie. Logout and "revoke all sessions" revoke the device tokens too.
- Password reset and "forgot password" flows require a fresh 2FA challenge — they cannot reuse a recently-passed 2FA. Each 2FA is bound to the current action.
- 2FA verification is bound to the original login: the challenge is stored server-side with the login session id, and the verify step checks the id, not just the user.
- Backup codes are hashed at rest (Argon2id), single-use, and rotated when consumed or exposed.
- SMS 2FA is a fallback only and is flagged as such. Treat it as weaker than TOTP/WebAuthn.

**In review.** Any new 2FA step, any "remember device" code, any password-reset flow that touches 2FA.

## Login email truncation / oversize input (52-char email attack, RFC 5321)

**Failure mode.** The backend validates email length or shape only superficially, or the DB column is shorter than the input. An attacker registers `victim@<REDACTED:EMAIL>` (RFC 5321 allows local parts up to 64 chars and total length up to 254). At a downstream provider that *does* enforce a tighter limit, the address truncates — `victim@example.com` — and collides with the real account. The attacker then triggers a "forgot password" flow on the truncated address and receives the reset link.

**Rule.**

- Validate email addresses with a real parser (e.g. `email-validator`, `pydantic.EmailStr`, `validator.js`), with both the local part (≤ 64 chars) and the total length (≤ 254) explicitly checked.
- The DB column is wide enough for the longest valid address (`varchar(254)` minimum; treat as `text` if the engine allows).
- Normalize the email **before** persisting: lowercase, strip leading/trailing whitespace, NFC-normalize unicode (see *Unicode cloning of username*). The normalized form is what uniqueness, login, and password reset use — everywhere.
- The "password reset recipient" is the **original** email address, not the truncated one. Never let a downstream provider's length limit decide who receives a reset.
- For federated login (Google, etc.), the trusted provider's email is canonical — but the app still normalizes the local copy to the same form.
- Reject address literals (`user@[10.0.0.1]`), display names embedded in the address (`"Real Name" <a@b>`), and quoted local parts from any login path.
- Logins, signups, password resets, and email change all go through the same normalization and uniqueness check.

**In review.** Any new email field, any new signup or reset path, any DB schema with a `varchar(<254)` email column.

## GraphQL alias abuse (request smuggling, batching DoS, query-depth DoS)

**Failure mode.** A GraphQL endpoint accepts arbitrary aliases and batched queries. The attacker aliases the same mutation many times in one document (`a: doThing(x: 1), b: doThing(x: 2), ...`) to multiply the server-side cost by the alias count, or aliases introspection queries to leak schema, or aliases field resolvers to time-oracle a downstream system.

**Rule.**

- Persisted operations only in production. The server accepts only operation names that are in the allowlist; ad-hoc queries are rejected outside dev.
- Per-request cost limits: query depth (e.g. ≤ 10), total alias count (e.g. ≤ 50), field count, and a server-side complexity budget. Reject the request before execution if it exceeds.
- Per-IP and per-user rate limits on GraphQL requests, applied *before* parsing where possible.
- Disable introspection in production; allow it only behind a feature flag for staging or for explicitly allowlisted internal users.
- Set a max-requests-per-connection on the WebSocket / `subscribe` transport, with an idle timeout. The HTTP request handler has a strict overall timeout.
- Validate that aliases are not used to smuggle duplicate mutations that should not be batchable (e.g. a `transferFunds` mutation — single-alias only).
- The schema's N+1 traps are closed with dataloader-style batching or a query planner, and the cost limits above are the second line of defense.

**In review.** Any new GraphQL schema, any change to a persisted-operations list, any rate-limit change.

## ReDoS (regular-expression denial of service)

**Failure mode.** A regex is run on user-controlled input and the input can be crafted so the regex backtracks catastrophically — `(a+)+$` against `aaaa...!` is the canonical example. The server hangs one worker per request, and a small number of requests takes down the service.

**Rule.**

- Treat every regex used on user-controlled input as a potential ReDoS vector until proven otherwise. Inputs that reach regexes: emails, URLs, usernames, search queries, JSON paths, header values, query strings, paths.
- Static analysis: run a ReDoS detector (`recheck`, `redos-detector`, `safe-regex`) over any new regex. Reject any pattern flagged as exponential.
- Review regexes by hand for nested quantifiers (`(x+)+`, `(x|y+)*`, `(x*)*`), alternations inside quantifiers, and unbounded repetition. Refactor to linear patterns (atomic groups, possessive quantifiers in PCRE, possessive-equivalent rewrites in RE2 / `re2`).
- Use a regex engine with a backtracking bound or a timeout. Node's `node:re2`, Rust's `regex` crate, and Go's `regexp` are linear-time by design. For `RegExp` in V8, set a per-match timeout via the runtime option or wrap the call in a worker with a deadline.
- Reject input that exceeds a sensible length before the regex (e.g. 4 KB for emails, 256 chars for usernames). The limit is enforced regardless of the regex.
- Do not construct a regex from user input (`new RegExp(userInput)`). If you must, escape it and validate the result compiles to a safe pattern.

**In review.** Any new regex, any new search or filter path, any change to a router that accepts regex routes on user input.

## Prototype pollution (Object.assign / spread / merge of untrusted keys)

**Failure mode.** A merge, assign, or deep-clone of a user-supplied object copies `__proto__`, `constructor`, or `prototype` keys into the target, mutating `Object.prototype`. Every subsequent object lookup in the process — including ones far from the merge site — picks up the polluted property. The classic endgames: a polluted template path resolves to attacker-controlled files, or a polluted config flag flips an admin check.

**Rule.**

- Never `Object.assign({}, untrusted)` or `{...untrusted}` into a target that lives in the same process; always create the target first and copy enumerable own properties.
- For deep-merge helpers, every recursive call skips the keys `__proto__`, `constructor`, `prototype`. Hard-coded list, not configurable.
- Use `Object.create(null)` for maps keyed by user input, including URL params, header names, JSON keys used as lookups. The lack of prototype means pollution is mechanically impossible.
- Validate JSON input against a schema (zod, pydantic, JSON Schema with `additionalProperties: false`) before merging. The schema is the gate, not the merge.
- For TypeScript: never type-erase into `any` to accept untyped input. The schema validator is the boundary.
- Node 18+ has `structuredClone` for safe cloning; use it for cross-trust-boundary copies instead of JSON-roundtrip-with-`__proto__`.
- The `JSON.parse` result is fine to read field-by-field; it is not safe to spread or merge.

**In review.** Any merge, clone, or assign of user-supplied objects; any deep-merge helper; any code that builds a config object from a request body.

## Template / SSTI injection (server-side template, expression eval)

**Failure mode.** A user-controlled value is concatenated into a template string (`Hello, ${name}`), passed to `eval`, `new Function`, or rendered by a templating engine that evaluates expressions (Pug, Nunjucks with auto-escape off, EJS with `<%- %>`, Mako, Jinja2 with `|safe`, Twig `{% set %}`). The attacker injects a directive or expression that reads env, runs code, or escapes the sandbox.

**Rule.**

- Templates are written by trusted developers; user input is passed as **data**, never concatenated into the template source.
- The template engine runs with auto-escape on for HTML output. The output type matches the input type (`html` for HTML, `text` for plain text, `url` for URLs, `attr` for HTML attributes, `js` for JS string literals).
- Do not call `eval`, `new Function`, `vm.runInThisContext`, or `child_process.exec`/`spawn` with any string that contains user input. Spawning processes takes args, not a shell string.
- Sandbox escape is not the only failure mode: even unsandboxed Jinja2 is dangerous. Disable Jinja2's `Environment.globals` and `Environment.autoescape=false` in any path that renders user data. Do not expose `__class__`, `__mro__`, `__subclasses__` to any template variable.
- For React/JSX: never `dangerouslySetInnerHTML` with unsanitized input. For Vue: `v-html` only on sanitized input. For Angular: do not use `bypassSecurityTrustHtml` on untrusted data.
- Email templates, PDF templates, and CSV templates are the same problem — escape at the output boundary by type.

**In review.** Any new template render, any `eval`, any `dangerouslySetInnerHTML`, any `|safe`.

## XXE file read (XML external entity)

**Failure mode.** An XML parser processes external entities by default and resolves them. An attacker submits an XML payload with `<!ENTITY xxe SYSTEM "file:///etc/passwd">` and reads server-side files — or `http://internal/` URLs for SSRF, or `expect://` for code execution on vulnerable libs.

**Rule.**

- All XML parsing in the app disables DTDs and external entities. In Node: `libxmljs` with `noent: false`, `xml2js` with no DTD support, `@xmldom/xmldom` with `errorHandler` that rejects DTDs, or `fast-xml-parser` with `processEntities: false`. In Python: `lxml` with `resolve_entities=False`, `defusedxml` for stdlib parsers.
- Reject documents that contain a `<!DOCTYPE>` declaration at all. Hard rule for app-facing XML.
- For SOAP / SAML / WSDL: configure the underlying XML parser with the same restrictions. SAML-specific rules are in *SAML bypass*.
- XML schemas that require entity resolution are a smell — push back, or run the schema against a hardened parser.
- Validate any XML input against an XSD or a JSON-Schema equivalent at the same boundary; do not parse "to look at it" first.

**In review.** Any new XML parsing, any SOAP/SAML/XSLT integration, any `parseString`, `etree.parse`, `XMLParser`.

## Padding-oracle on encrypted cookies / AES-CBC

**Failure mode.** The app encrypts session data with AES-CBC (no auth) and the decryption endpoint returns distinct errors for "bad padding" vs "valid ciphertext, wrong key" — the padding oracle. The attacker modifies a ciphertext byte, sends it, and reads the error. Bit by bit, they recover the plaintext, and they can also forge new ciphertexts (e.g. flip a role bit).

**Rule.**

- Use authenticated encryption: AES-GCM, ChaCha20-Poly1305. Encrypt-then-MAC is acceptable but slower; AEAD is preferred. AAD binds the ciphertext to its context (user id, expiry, version).
- The cookie format is `version || iv || ciphertext || tag`, with `version` checked first. Older versions are dropped; never support an "old format" without AEAD in production.
- Decrypt failures return one and only one error. The error does not distinguish "bad padding", "bad MAC", "expired", or "wrong user". The internal detail is logged, not returned.
- Constant-time comparison for any tag check. Never compare with `===`.
- Do not expose a decrypt-or-encrypt endpoint over HTTP. The decrypt is internal to the request handler.
- Rotate the key on any suspicion of oracle traffic (i.e. on the first decrypt failure storm).

**In review.** Any new encrypted cookie, any change to a crypto helper, any decryption endpoint that returns different errors for different failure modes.

## Timing attacks (string compare, early returns, branchy checks)

**Failure mode.** A secret comparison (`if (token === storedToken)`), a permission check (`if (user.id === victimId) return ...`), or an early-return on a known-bad input takes measurably different time depending on the input. The attacker measures the response time, statistically recovers bytes, and eventually the whole secret or the existence of a record.

**Rule.**

- All secret comparisons go through `crypto.timingSafeEqual` (Node), `hmac.compare_digest` (Python), or the language's constant-time primitive. Never `===` on a token, signature, MAC, password hash, or session id.
- Secret-bearing computations run on a fixed time path: no `if (byte === expectedByte) return early;` and no early-exit on the first differing byte.
- For non-secret existence checks (does a user with this email exist?), make the response time constant by performing a dummy equal-cost operation on the not-found path — e.g. a bcrypt compare against a dummy hash.
- Password verification uses a KDF (Argon2id, bcrypt, scrypt) — the compare inside the KDF library is constant-time. The wrapper still does not branch on the outcome before the verify completes.
- Do not include attacker-controlled data in error logs with `if (err.code === 'BAD_TOKEN') log(...); else log(...)` patterns that leak timing.
- For long-lived tokens (API keys, OAuth bearer), the verifier hashes the token and compares against the hashed-at-rest value — also constant-time.

**In review.** Any new `===` on a secret, any permission check with early returns, any endpoint that reveals existence by timing.

## Math.random / weak RNG for tokens

**Failure mode.** A session id, password-reset token, email-confirmation token, CSRF token, or invitation link is generated from `Math.random()`, `Date.now()`, a counter, or `crypto.randomBytes(16)` truncated or XOR'd against a guessable input. `Math.random()` is not cryptographically secure (V8 uses xorshift128+, predictable from a few outputs). The attacker recovers recent tokens, or the next one.

**Rule.**

- All security-relevant tokens (session ids, password reset, email confirm, CSRF, magic link, API keys) are generated with a CSPRNG: `crypto.randomBytes(32)` (Node), `secrets.token_urlsafe(32)` (Python), `crypto.getRandomValues` (browser), `crypto/rand` (Go).
- The token is at least 128 bits of entropy. URL-safe base64 of 16 random bytes is the minimum; 32 bytes is the safe choice.
- Tokens are stored hashed (SHA-256 or Argon2id) at rest. The plaintext is only in the outbound email or the cookie value.
- The token is single-use and time-bounded (e.g. 1 hour for reset/confirm).
- Do not seed a PRNG with a guessable value (`Date.now()`, PID, user id). Do not use `Math.random()` even as part of a mix.
- The verification step is constant-time (see *Timing attacks*) and rejects after a small number of attempts per token.

**In review.** Any new token, any session id generator, any "random" helper.

## Postgres RLS view bypass (`SECURITY DEFINER`, `BYPASSRLS`, superuser)

**Failure mode.** A view is created as `SECURITY DEFINER` (runs as the view owner) and `SELECT`s from an RLS-protected table. The caller is granted access to the view but not to the table; the view owner is the table owner or a privileged role, so RLS is bypassed when querying the view. A more common variant: a function or migration runs as a `BYPASSRLS` role and is invoked from a request path.

**Rule.**

- Views over RLS-protected tables run with the **invoker's** permissions, not the definer's. Either omit `SECURITY DEFINER`, or explicitly use `SECURITY INVOKER`. The default is `INVOKER` — but if a migration adds `DEFINER`, that's the bug.
- The migration role and any owner role for app-side views are separate from the request-time DB role, and the request-time role does **not** have `BYPASSRLS`.
- For "admin views" that genuinely need to bypass RLS (e.g. an ops query), the access is gated by a separate role with `BYPASSRLS`, and the application never logs in as that role on a request path. The ops query lives in a separate connection / a separate script.
- Postgres functions used on a request path: `SECURITY INVOKER`. Any `SECURITY DEFINER` function called from a request handler is a finding.
- Test the bypass: as the request-time role, run `SELECT * FROM <view>` for a row you should not see per the table's RLS. If it returns, the view is the leak.
- Audit `pg_catalog.pg_views` and `information_schema.routine_privileges` for `SECURITY DEFINER` in any new migration.

**In review.** Any new view, any new function with `SECURITY`, any new migration that touches roles.

## Unicode cloning / homoglyph / normalization attack on usernames

**Failure mode.** A username is compared or stored as raw UTF-8 without normalization, or compared case-insensitively in one place and case-sensitively in another. The attacker registers `Admin` (capital A, Cyrillic `а` instead of Latin `a`) — visually identical to the real admin. They get the same privileges or impersonate the real admin to other users.

**Rule.**

- All usernames, display names, and identity fields are Unicode-normalized to **NFC** at the boundary, then lowercased (or case-folded per `Unicode Case Folding`). The normalized form is the canonical form everywhere — storage, lookup, comparison, login, audit, display.
- Reject characters that are confusable with letters/digits under the Unicode `IdentifierProfile` for any field that participates in identity or role assignment: zero-width spaces (`U+200B`, `U+200C`, `U+200D`, `U+FEFF`), bidi controls (`U+202A`–`U+202E`), joined letters, and surrogate pair edge cases.
- For fields that *display* (display name, comment body), render with a font that distinguishes confusable scripts (`script=` font fallback in CSS), or run a confusable detector (`confusables` library) and flag duplicates.
- The uniqueness constraint is on the normalized form. Two strings that differ only by case or by confusable characters are treated as the same identity.
- Login attempts: the submitted identifier is normalized the same way; a match to a stored normalized value is the only way through.
- Email fields use the same NFC + lowercase rule (see *Login email truncation*).
- For OAuth: the IdP-supplied `name` and `preferred_username` claims are normalized too before storage.

**In review.** Any new identity field, any case-insensitive lookup, any display name that affects role or mention.

## SSRF, redirects, and unconstrained outbound (related, in scope)

**Failure mode.** A user-controlled URL is fetched server-side (a "link preview" feature, a webhook URL, an OAuth callback allowlist check, an avatar fetch). The attacker points it at `http://169.254.169.254/latest/meta-data/` (cloud metadata), `http://localhost:6379/` (internal Redis), or `http://internal.svc/`, and reads internal state. A second variant: the server follows redirects without re-checking the destination, so an attacker-controlled 302 turns an allowlisted host into an internal one.

**Rule.**

- Outbound URL fetches resolve the hostname **before** the request, check it against an allowlist (or a blocklist of CIDRs: `127.0.0.0/8`, `10.0.0.0/8`, `172.16.0.0/12`, `192.168.0.0/16`, `169.254.0.0/16`, `100.64.0.0/10`, `0.0.0.0/8`, `::1/128`, `fc00::/7`, `fe80::/10`), and reject if the resolved address is private or link-local. Re-check after every redirect.
- The fetcher does **not** follow redirects to a different host. If the response is a 3xx, validate the new URL the same way and stop after a small hop count (≤ 3).
- IMDS access is blocked at the network layer (cloud) and at the app layer (allowlist). AWS IMDSv2 is required, with `hop-limit=1`.
- Webhook receivers accept only HTTPS, with cert validation, and the secret is verified per request (per *OAuth email spoof* / webhook signing rules).
- "Open redirect" responses — `Location: <userInput>` — are not allowed. Redirect destinations are a closed set (the same origin, or a per-app allowlist).

**In review.** Any new outbound fetch, any new webhook receiver, any redirect endpoint.

---

# Review checklist

When reviewing a change for security posture, walk this list. The first block is the four pillars; the second is the named attack classes that the change might touch.

## Four pillars

- **RBAC:** new endpoint declares the permission it requires; the matrix is updated; the check runs before any read/write; failure is logged.
- **Zero trust:** the request authenticates a token; the token is re-validated; the tenant header is validated server-side; input passes schema validation before use.
- **No frontend keys:** no secret-looking string in `frontend/**` or any code that builds the bundle. Env files used by the frontend contain only public values. Build artifacts have no secrets (grep the dist).
- **RLS:** new tenant-scoped tables have RLS enabled and policies; existing tables touched by the change still pass the bypass test; indexes lead with the tenant key; no `SECURITY DEFINER` view or function in the request path.

## Named attack classes — pick the ones that apply

- **HTTP/2 rapid reset** — if the change touches the proxy, the load balancer, or the HTTP/2 listener.
- **Request smuggling** — if the change touches proxy ↔ backend framing, keep-alive, or content-length.
- **Cache poisoning** — if the change touches the cache key, the `Vary` header, or any new cached route.
- **Spoofing IP headers** — if the change reads a forwarded header, rate-limits by IP, or logs a "client IP".
- **WebSocket hijacking** — if the change touches a WebSocket upgrade.
- **SAML bypass** — if the change touches a SAML library or callback.
- **OAuth email spoof** — if the change touches an OAuth callback, login, or account merge.
- **JWT algorithm spoofing** — if the change touches a JWT verifier or library config.
- **2FA replay** — if the change touches TOTP/HOTP, "trusted device", password reset, or backup codes.
- **Login email truncation** — if the change touches an email field, signup, login, or password reset.
- **GraphQL alias abuse** — if the change touches a GraphQL schema, persisted operations, or rate limits.
- **ReDoS** — if the change touches a regex on user input, or any new search/filter.
- **Prototype pollution** — if the change merges, spreads, clones, or assigns user-supplied objects.
- **Template / SSTI injection** — if the change touches a template render, `eval`, or `dangerouslySetInnerHTML`.
- **XXE file read** — if the change parses XML.
- **Padding oracle** — if the change touches an encrypted cookie or AEAD helper.
- **Timing attacks** — if the change compares secrets, checks existence, or wraps a password verifier.
- **Math.random tokens** — if the change generates any token, session id, or reset link.
- **RLS view bypass** — if the change adds a view, a function, or a migration that touches roles.
- **Unicode cloning** — if the change touches a username, display name, identity field, or login.
- **SSRF / open redirect** — if the change fetches a user-supplied URL or issues a redirect.

## Cross-cutting

- **Logging:** auth failures and permission denials are logged with `{ requestId, userId, action }`; no tokens or passwords are logged.
- **Secret access:** the agent asked before opening any `.env` or key file, and used only names and masked values from it.
- **Secrets:** any secret read from env is consumed server-side only; rotation is documented; raw values are never written to `.ai/` (see `pii-redaction`) and never printed to the terminal (see `secret-hygiene`).

## Anti-patterns to refuse

Architecture:

- "Trust the frontend to send the user id" — always read it from the verified token.
- "It's an internal service, no auth needed" — internal services authenticate too.
- "We'll add RLS later" — add it now, before the table holds real data.
- "Hard-code the role for testing, we'll fix it" — gate the test with a permission like everything else.
- "Just put the key in `VITE_*` so it gets baked in" — no. Frontend env is public.
- "Hide the secret in the bundle" — anything in the bundle is not a secret.
- "It's just a view, simpler than a query" — if the view is `SECURITY DEFINER`, the request path bypasses RLS.

Named attack classes:

- "We'll add CSRF later" — and "we'll fix the JWT verifier later" — same answer: fix it now.
- "The OAuth callback already gives us email_verified" — *enforce* it, don't read it and hope.
- "TOTP has a 30-second window, replays don't matter" — single-use, mark the counter consumed.
- "Just `eval` this one field" — there is no one field. Use a real parser.
- "Math.random is fine for non-security" — and it is *not* fine for tokens, ever.
- "The regex is short, it can't ReDoS" — run the detector anyway.
- "Spread the request body into the config" — that's prototype pollution.
- "OAuth callback reads `email` and trusts it" — see *OAuth email spoof*.
- "Email column is `varchar(120)`" — RFC says 254.
- "Compare with `===`" — only for non-secret values.
- "Accept both signed and unsigned SAML for backwards compat" — reject unsigned, full stop.
- "Cache by URL" — without the auth and tenant component in the key, that's poisoning.

## Scope

Applies to every code change that touches auth, permissions, data access, secrets handling, network handling, or the request path. The four pillars and the named attack classes are checked together; they are not separate review passes. Sits on top of the engineering standards in `AGENTS.md` (structured logging, soft delete, multi-tenant keys) and the `pii-redaction`, `secret-hygiene`, and `docker-testing` skills.
