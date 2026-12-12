#pragma once

#include <string>

namespace web {

// Stub. Real implementation:
//   1. Receive POST /api/auth/login with username + password.
//   2. Pull bcrypt hash from Vault path secret/auth/users/<username>/hash.
//   3. Verify password.
//   4. Mint HS256 JWT (15 min) and refresh token (24 h).
//   5. Return JSON: { access_token, refresh_token, expires_in: 900 }.
//
// Returns true on success and fills the response body.
bool handle_login(const std::string& request_body, std::string& response_body);

}  // namespace web
