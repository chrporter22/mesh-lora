#include "cpp_log/redact.h"

namespace cpp_log {

std::string redact(std::string_view s) {
    // Stub: real implementation matches the secret-hygiene skill's regex
    // list (token-shaped strings, JWT-shaped strings, PSK-shaped hex, etc.)
    // and replaces matches with "<REDACTED>". Lands when the first secret
    // shape is wired.
    return std::string(s);
}

}  // namespace cpp_log
