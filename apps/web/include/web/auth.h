#pragma once

#include "cpp_http/parser.h"

#include <string>

namespace web {

// POST /api/auth/login handler (PRD §9).
//   1. Parse {username, password} JSON from request_body.
//   2. Look up bcrypt hash from users table via libpqxx (db_url).
//   3. Verify password with glibc crypt_r($2b$...).
//   4. On success: mint HS256 JWT (15 min) via libjwt, signed with
//      jwt_secret. Mint a random refresh token (24 h) — stored only as
//      a hash; plain-text is returned once in the response.
//   5. Return JSON { access_token, refresh_token, expires_in: 900 }.
//
// Returns 200 + AuthTokens JSON on success, 401/400/500 on failure.
// The bcrypt hash, password, JWT secret, and refresh-token plain text
// are NEVER logged (cpp_log::redact masks the field names; we also avoid
// logging the values entirely).
cpp_http::Response handle_login(const std::string& db_url,
                                 const std::string& jwt_secret,
                                 const std::string& request_body);

// Helper exposed for tests: hash a password with $2a$ cost N. Uses glibc
// crypt_r() (libcrypt) which supports bcrypt since glibc 2.36. Debian
// bookworm ships glibc 2.36, so no external bcrypt library is needed.
//
// Returns the full $2a$...$... hash string. Throws std::runtime_error if
// crypt_r() returns an empty string (e.g. invalid cost or salt).
std::string bcrypt_hash(const std::string& password, int cost = 12);

// Helper exposed for tests: verify a password against a bcrypt hash.
// Returns true iff the password matches. Caller must ensure the hash is
// a valid bcrypt string (starts with $2a$ / $2b$ / $2y$).
bool bcrypt_verify(const std::string& password, const std::string& hash);

}  // namespace web
