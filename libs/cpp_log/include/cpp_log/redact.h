#pragma once

#include <string>
#include <string_view>

namespace cpp_log {

// Replace any value matching the secret-hygiene regex list with
// "<REDACTED>". Used by the structured logger before writing.
//
// Real regex list lands when the first secret shape is wired. For now
// the no-op implementation lets the rest of the logger compile.
std::string redact(std::string_view s);

}  // namespace cpp_log
