#pragma once

#include <string>
#include <string_view>

namespace cpp_log {

// Mask values before they hit stdout. The logger calls this on every value
// in a log call. Returns "<REDACTED>" if the value (or the key/value pair)
// matches the secret-hygiene list, otherwise returns the value unchanged.
//
// Masking rules (PRD §9 + secret-hygiene skill):
//   1. Sensitive field names — the key matches /password|secret|token|psk|
//      api_key|access_token|refresh_token|bcrypt_hash|hash/i → mask value.
//   2. JWT shape — value matches /^eyJ[A-Za-z0-9_-]+\.eyJ[A-Za-z0-9_-]+\.[A-Za-z0-9_-]+$/ → mask.
//   3. bcrypt hash shape — value matches /^\$2[aby]\$\d{2}\$[./A-Za-z0-9]{53}$/ → mask.
//   4. Long hex (32+ chars, only hex digits) — likely PSK or hash → mask.
//
// New rules land here when the first new secret shape appears.
std::string redact(std::string_view key, std::string_view value);

// Backwards-compatible overload for legacy callers (service/action args):
// masks purely on value shape.
std::string redact(std::string_view value);

}  // namespace cpp_log