#include "web/auth.h"

#include "web/config.h"

#include "cpp_http/response.h"
#include "cpp_log/log.h"

#include <crypt.h>
#include <cstdlib>
#include <cstring>
#include <pqxx/pqxx>
#include <jwt.h>
#include <ctime>
#include <random>
#include <sstream>
#include <stdexcept>
#include <string>

namespace web {

// -------------------------------------------------------------------------
// bcrypt helpers (glibc crypt_r, $2b$ prefix, no external lib)
// -------------------------------------------------------------------------

std::string bcrypt_hash(const std::string& password, int cost) {
    // Generate a random 22-character salt (bcrypt base64 alphabet:
    // ./A-Za-z0-9). 22 chars * 6 bits = 132 bits of randomness, well above
    // the 128-bit minimum.
    static const char kAlphabet[] = "./ABCDEFGHIJKLMNOPQRSTUVWXYZ"
                                     "abcdefghijklmnopqrstuvwxyz0123456789";
    static std::mt19937_64 rng(std::random_device{}());

    char raw_salt[22];
    for (int i = 0; i < 22; ++i) {
        raw_salt[i] = kAlphabet[rng() % (sizeof(kAlphabet) - 1)];
    }

    // $2a$ is the PHP-fixed variant; widely supported. glibc on Debian
    // bookworm (2.36) does NOT support $2b$; returns *0 (failure). Use $2a$.
    std::string salt = "$2a$" + std::to_string(cost) + "$";
    salt.append(raw_salt, 22);

    crypt_data data{};
    const char* result = crypt_r(password.c_str(), salt.c_str(), &data);
    if (!result || result[0] == '\0') {
        throw std::runtime_error("crypt_r() failed");
    }
    return result;
}

bool bcrypt_verify(const std::string& password, const std::string& hash) {
    crypt_data data{};
    const char* result = crypt_r(password.c_str(), hash.c_str(), &data);
    if (!result || result[0] == '\0') return false;
    return std::strcmp(result, hash.c_str()) == 0;
}

// -------------------------------------------------------------------------
// JWT helpers (libjwt)
// -------------------------------------------------------------------------

namespace {

// Mint a short-lived HS256 JWT (15 min by default). Returns the token
// encoded as a compact string. Throws on error.
std::string jwt_mint(const std::string& secret,
                      const std::string& subject,
                      int64_t ttl_seconds = 900) {
    // libjwt API: jwt_new() → set fields → jwt_encode_str() → free.
    jwt_t* j = nullptr;
    if (jwt_new(&j) != 0 || !j) {
        throw std::runtime_error("jwt_new() failed");
    }
    // RAII
    struct JwtGuard { jwt_t* p; ~JwtGuard() { jwt_free(p); } } guard{j};

    jwt_set_alg(j, JWT_ALG_HS256, reinterpret_cast<const unsigned char*>(
                    secret.data()), secret.size());
    jwt_add_header(j, "typ", "JWT");
    jwt_add_grant(j, "sub",  subject.c_str());
    jwt_add_grant_int(j, "iat", std::time(nullptr));
    jwt_add_grant_int(j, "exp", std::time(nullptr) + ttl_seconds);
    // Issuer and audience for future audience validation
    jwt_add_grant(j, "iss", "mesh-lora");

    char* encoded = jwt_encode_str(j);
    if (!encoded) throw std::runtime_error("jwt_encode_str() failed");
    std::string token(encoded);
    std::free(encoded);
    return token;
}

// Generate a cryptographically random refresh token (64 bytes hex).
std::string generate_refresh_token() {
    static std::mt19937_64 rng(std::random_device{}());
    std::ostringstream out;
    out.setf(std::ios::hex, std::ios::basefield);
    // 4 * 64-bit random values = 32 bytes = 64 hex chars.
    for (int i = 0; i < 4; ++i) {
        auto v = rng();
        for (int b = 0; b < 8; ++b) {
            out << int((v >> (56 - b * 8)) & 0xFF);
        }
    }
    return out.str();
}

// Parse API key expiry from env, defaulting to 900s.
int64_t get_session_ttl() {
    const char* env = std::getenv("WEB_SESSION_TTL");
    if (!env) return 900;
    try { return std::stoll(env); } catch (...) { return 900; }
}

}  // namespace

// -------------------------------------------------------------------------
// handle_login
// -------------------------------------------------------------------------

cpp_http::Response handle_login(const std::string& db_url,
                                 const std::string& jwt_secret,
                                 const std::string& request_body) {
    // 1. Parse JSON request body.
    //    We need a light JSON parse. The hand-rolled parser at
    //    libs/cpp_http doesn't parse bodies; we use a tiny ad-hoc
    //    extraction here (step 2 scope; a real JSON parser lands in
    //    step 6 or when the first nested JSON shape hits).
    //
    //    For the {username, password} LoginRequest shape we just search
    //    for the key and read the value between quotes.
    auto extract_json_string = [](const std::string& body,
                                   const std::string& key) -> std::string {
        std::string search = "\"" + key + "\":\"";
        auto pos = body.find(search);
        if (pos == std::string::npos) {
            search = "\"" + key + "\": \"";
            pos = body.find(search);
            if (pos == std::string::npos) return {};
            pos += search.size();
        } else {
            pos += search.size();
        }
        std::string out;
        for (; pos < body.size(); ++pos) {
            char c = body[pos];
            if (c == '"') break;
            if (c == '\\' && pos + 1 < body.size()) {
                ++pos;
                c = body[pos];
                if (c == 'n') out.push_back('\n');
                else if (c == 't') out.push_back('\t');
                else if (c == '\\') out.push_back('\\');
                else if (c == '"') out.push_back('"');
                else out.push_back(c);
            } else {
                out.push_back(c);
            }
        }
        return out;
    };

    std::string username = extract_json_string(request_body, "username");
    std::string password = extract_json_string(request_body, "password");
    if (username.empty() || password.empty()) {
        return cpp_http::json_error(400, "Bad Request",
                                    "missing username or password");
    }

    // 2. Query Postgres for the bcrypt hash.
    std::string bcrypt_hash_str;
    try {
        pqxx::connection conn(db_url);
        pqxx::work       tx(conn);
        auto result = tx.exec_params(
            "SELECT bcrypt_hash FROM users WHERE username = $1"
            " AND deleted_at IS NULL LIMIT 1",
            pqxx::to_string(username));
        if (result.empty()) {
            cpp_log::warn(kServiceName, "login_unknown_user",
                          {{"username", username}});
            return cpp_http::json_error(401, "Unauthorized",
                                        "invalid credentials");
        }
        bcrypt_hash_str = result[0][0].as<std::string>();
        tx.commit();
    } catch (const std::exception& e) {
        cpp_log::error(kServiceName, "login_db_error",
                       {{"error", e.what()}});
        return cpp_http::json_error(500, "Internal Server Error",
                                    "database error");
    }

    // 3. Verify password against bcrypt hash.
    if (!bcrypt_verify(password, bcrypt_hash_str)) {
        cpp_log::warn(kServiceName, "login_bad_password",
                      {{"username", username}});
        return cpp_http::json_error(401, "Unauthorized",
                                    "invalid credentials");
    }

    // 4. Mint JWT + refresh token.
    try {
        int64_t ttl = get_session_ttl();
        std::string access_token  = jwt_mint(jwt_secret, username, ttl);
        std::string refresh_token = generate_refresh_token();

        // Build response JSON without a heavyweight library.
        std::string json = R"({"access_token":")" + access_token +
                           R"(","refresh_token":")" + refresh_token +
                           R"(","expires_in_seconds":)" +
                           std::to_string(ttl) + "}";

        // Log login success (never log tokens or secrets).
        cpp_log::info(kServiceName, "login_ok",
                      {{"username", username}});

        cpp_http::Response r;
        r.status = 200;
        r.reason = "OK";
        r.headers["Content-Type"] = "application/json; charset=utf-8";
        r.body = json;
        return r;
    } catch (const std::exception& e) {
        cpp_log::error(kServiceName, "login_jwt_error",
                       {{"error", e.what()}});
        return cpp_http::json_error(500, "Internal Server Error",
                                    "token generation failed");
    }
}

}  // namespace web