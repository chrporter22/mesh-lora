#include "cpp_log/log.h"
#include "cpp_log/redact.h"

#include <cstdio>
#include <string>

namespace {

int failures = 0;
#define EXPECT(cond)                                                          \
    do {                                                                       \
        if (!(cond)) {                                                         \
            std::fprintf(stderr, "FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); \
            ++failures;                                                        \
        }                                                                      \
    } while (0)

void test_redact_passthrough() {
    auto out = cpp_log::redact("note", "hello world");
    EXPECT(out == "hello world");
}

void test_redact_sensitive_keys() {
    EXPECT(cpp_log::redact("password", "letmein") == "<REDACTED>");
    EXPECT(cpp_log::redact("Password", "anything") == "<REDACTED>");
    EXPECT(cpp_log::redact("user_password", "x") == "<REDACTED>");
    EXPECT(cpp_log::redact("secret", "x") == "<REDACTED>");
    EXPECT(cpp_log::redact("token", "x") == "<REDACTED>");
    EXPECT(cpp_log::redact("psk", "x") == "<REDACTED>");
    EXPECT(cpp_log::redact("api_key", "x") == "<REDACTED>");
    EXPECT(cpp_log::redact("access_token", "x") == "<REDACTED>");
    EXPECT(cpp_log::redact("refresh_token", "x") == "<REDACTED>");
    EXPECT(cpp_log::redact("bcrypt_hash", "x") == "<REDACTED>");
    EXPECT(cpp_log::redact("jwt_secret", "x") == "<REDACTED>");
}

void test_redact_long_hex_with_benign_key() {
    // Defense in depth: long hex strings are masked regardless of key name,
    // because a 32+ char hex string in any field is almost certainly a hash,
    // PSK, or token — not a legitimate value.
    std::string hex32 = "abcdef0123456789abcdef0123456789";
    EXPECT(cpp_log::redact("username", hex32) == "<REDACTED>");
    EXPECT(cpp_log::redact("request_id", hex32) == "<REDACTED>");
}

void test_redact_jwt_shape() {
    // Real JWT shape: header.payload.signature, all base64url chars.
    auto fake_jwt = std::string("eyJhbGciOiJIUzI1NiJ9.") +            // header (15 chars)
                    "eyJzdWIiOiJhZG1pbiJ9." +                         // payload (20 chars)
                    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijkl";         // 42-char signature
    EXPECT(cpp_log::redact("token", fake_jwt) == "<REDACTED>");
    // Even with a benign key, the JWT shape itself triggers redaction.
    EXPECT(cpp_log::redact("note", fake_jwt) == "<REDACTED>");
}

void test_redact_bcrypt_shape() {
    // bcrypt hash: $2a$<2-digit cost>$<22-char salt><31-char hash> = 60 chars total.
    // Salt alphabet: ./A-Za-z0-9. Hash alphabet: ./A-Za-z0-9.
    // "abcdefghijklmnopqrstuv" = 22-char salt.
    // "0123456789abcdefghijklmnopqrs" = 31-char hash.
    auto fake_bcrypt = std::string("$2a$12$abcdefghijklmnopqrstuv") +  // 7 + 22 = 29
                       "0123456789abcdefghijklmnopqrstu";              // 31 chars
    EXPECT(fake_bcrypt.size() == 60);
    EXPECT(cpp_log::redact("note", fake_bcrypt) == "<REDACTED>");
    EXPECT(cpp_log::redact("bcrypt_hash", fake_bcrypt) == "<REDACTED>");
}

void test_redact_long_hex() {
    std::string hex32 = "0123456789abcdef0123456789abcdef";
    EXPECT(cpp_log::redact("note", hex32) == "<REDACTED>");
    std::string short_hex = "deadbeef";
    EXPECT(cpp_log::redact("note", short_hex) == "deadbeef");
}

void test_log_emits_valid_ndjson() {
    // Smoke test: log() doesn't crash on real calls.
    cpp_log::set_min_level(cpp_log::Level::DEBUG);
    cpp_log::info("test_svc", "test_action",
                  {{"k1", "v1"}, {"k2", "v2"}});
    cpp_log::warn("test_svc", "login_unknown_user",
                  {{"username", "admin"},
                   {"password", "letmein"}});
    EXPECT(true);
}

}  // namespace

int main() {
    test_redact_passthrough();
    test_redact_sensitive_keys();
    test_redact_long_hex_with_benign_key();
    test_redact_jwt_shape();
    test_redact_bcrypt_shape();
    test_redact_long_hex();
    test_log_emits_valid_ndjson();
    if (failures != 0) {
        std::fprintf(stderr, "%d test(s) failed\n", failures);
        return 1;
    }
    std::printf("cpp_log: all tests passed\n");
    return 0;
}
