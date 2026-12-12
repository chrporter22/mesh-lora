#pragma once

#include <cstdint>
#include <optional>
#include <string>

namespace contract {

// Auth DTOs — used by apps/web for /api/auth/login + /api/auth/refresh.

struct LoginRequest {
    std::string username;
    std::string password;
};

struct RefreshRequest {
    std::string refresh_token;
};

struct AuthTokens {
    std::string access_token;
    std::string refresh_token;
    int64_t     expires_in_seconds = 900;   // 15 min per PRD §9
};

struct AuthError {
    int32_t     status = 401;
    std::string code;          // "invalid_credentials" | "rate_limited" | etc.
    std::string message;
};

}  // namespace contract
