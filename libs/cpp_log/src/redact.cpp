#include "cpp_log/redact.h"

#include <algorithm>
#include <cctype>
#include <string>

namespace cpp_log {

namespace {

bool icontains(std::string_view hay, std::string_view needle) {
    if (needle.size() > hay.size()) return false;
    auto tolower = [](unsigned char c) { return std::tolower(c); };
    for (size_t i = 0; i + needle.size() <= hay.size(); ++i) {
        bool ok = true;
        for (size_t j = 0; j < needle.size(); ++j) {
            if (tolower(hay[i + j]) != tolower(needle[j])) { ok = false; break; }
        }
        if (ok) return true;
    }
    return false;
}

// Sensitive-key check (case-insensitive substring match).
bool is_sensitive_key(std::string_view k) {
    static const char* sensitive[] = {
        "password", "passwd", "secret", "token", "psk",
        "api_key", "apikey", "access_token", "refresh_token",
        "bcrypt_hash", "jwt_secret",
    };
    for (const char* s : sensitive) {
        if (icontains(k, s)) return true;
    }
    return false;
}

// Value-shape checks.

// JWT compact serialization: header.payload.signature, all base64url.
// Heuristic: starts with "eyJ" (base64url("{")) and has two dots, all chars
// in the base64url alphabet.
bool is_jwt_shape(std::string_view v) {
    if (v.size() < 16 || v.substr(0, 3) != "eyJ") return false;
    size_t dot1 = v.find('.');
    if (dot1 == std::string_view::npos) return false;
    size_t dot2 = v.find('.', dot1 + 1);
    if (dot2 == std::string_view::npos) return false;
    for (char c : v) {
        if (!std::isalnum(static_cast<unsigned char>(c)) &&
            c != '-' && c != '_' && c != '.') return false;
    }
    return true;
}

// bcrypt hash: $2a$ / $2b$ / $2y$ <2-digit cost> $ <22-char salt + 31-char hash> = 60 chars total
bool is_bcrypt_shape(std::string_view v) {
    if (v.size() != 60) return false;
    if (v[0] != '$' || v[1] != '2') return false;
    char a = v[2];
    if (a != 'a' && a != 'b' && a != 'y') return false;
    if (v[3] != '$') return false;
    if (!std::isdigit(static_cast<unsigned char>(v[4])) ||
        !std::isdigit(static_cast<unsigned char>(v[5]))) return false;
    if (v[6] != '$') return false;
    for (size_t i = 7; i < v.size(); ++i) {
        char c = v[i];
        bool ok = (c >= 'A' && c <= 'Z') ||
                  (c >= 'a' && c <= 'z') ||
                  (c >= '0' && c <= '9') ||
                  c == '.' || c == '/';
        if (!ok) return false;
    }
    return true;
}

// Hex-only string ≥ 32 chars (likely PSK or hash).
bool is_long_hex(std::string_view v) {
    if (v.size() < 32) return false;
    for (char c : v) {
        if (!std::isxdigit(static_cast<unsigned char>(c))) return false;
    }
    return true;
}

constexpr const char* kRedacted = "<REDACTED>";

}  // namespace

std::string redact(std::string_view key, std::string_view value) {
    if (is_sensitive_key(key)) return kRedacted;
    if (is_jwt_shape(value))   return kRedacted;
    if (is_bcrypt_shape(value)) return kRedacted;
    if (is_long_hex(value))    return kRedacted;
    return std::string(value);
}

std::string redact(std::string_view value) {
    if (is_jwt_shape(value))    return kRedacted;
    if (is_bcrypt_shape(value)) return kRedacted;
    if (is_long_hex(value))     return kRedacted;
    return std::string(value);
}

}  // namespace cpp_log
