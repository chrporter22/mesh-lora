// Idempotent admin-user seeder. Run as the first step of the web service
// entrypoint (or once manually in dev) to ensure an admin row exists in
// the users table.
//
// Reads WEB_DB_URL, WEB_ADMIN_USERNAME, WEB_ADMIN_PASSWORD from the
// environment. If the username already exists, the seeder is a no-op.
// If WEB_ADMIN_USERNAME is unset, the seeder exits 0 without touching
// the database (useful for P3+ when users are managed differently).
//
// Build: linked with apps/web/auth.o + libpqxx + libcrypt.

#include "web/auth.h"
#include "web/config.h"

#include "cpp_log/log.h"

#include <pqxx/pqxx>
#include <cstdlib>
#include <string>

namespace {

const char* env_or_null(const char* k) {
    const char* v = std::getenv(k);
    return (v && *v) ? v : nullptr;
}

}  // namespace

int main() {
    const char* db_url = env_or_null("WEB_DB_URL");
    const char* user   = env_or_null("WEB_ADMIN_USERNAME");
    const char* pw     = env_or_null("WEB_ADMIN_PASSWORD");
    const char* org    = env_or_null("WEB_ADMIN_ORG");
    if (!org) org = "org_default";

    if (!db_url) {
        cpp_log::warn(web::kServiceName, "seed_skip",
                      {{"reason", "WEB_DB_URL_unset"}});
        return 0;
    }
    if (!user || !pw) {
        cpp_log::warn(web::kServiceName, "seed_skip",
                      {{"reason", "WEB_ADMIN_USERNAME_or_PASSWORD_unset"}});
        return 0;
    }

    try {
        pqxx::connection conn(db_url);
        pqxx::work       tx(conn);

        // Cheap existence check; skip the heavy bcrypt hash if not needed.
        auto existing = tx.exec_params(
            "SELECT 1 FROM users WHERE username = $1 AND deleted_at IS NULL",
            pqxx::to_string(user));
        if (!existing.empty()) {
            cpp_log::info(web::kServiceName, "seed_existing",
                          {{"username", user}});
            tx.commit();
            return 0;
        }

        std::string hash = web::bcrypt_hash(pw);
        tx.exec_params(
            "INSERT INTO users (username, bcrypt_hash, organization_id) "
            "VALUES ($1, $2, $3)",
            pqxx::to_string(user), hash, pqxx::to_string(org));
        tx.commit();
        cpp_log::info(web::kServiceName, "seed_inserted",
                      {{"username", user},
                       {"organization_id", org}});
        return 0;
    } catch (const std::exception& e) {
        cpp_log::error(web::kServiceName, "seed_failed",
                       {{"error", e.what()}});
        return 1;
    }
}
