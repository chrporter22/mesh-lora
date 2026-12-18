#pragma once

#include "cpp_http/parser.h"
#include "cpp_http/server.h"

#include <filesystem>
#include <string>

namespace web {

struct RouterDeps {
    // Document root for static files.
    std::filesystem::path public_dir;
    // Postgres connection string for /api/auth/login. Empty disables the
    // endpoint (returns 503 Service Unavailable). The web service reads
    // this from env at startup.
    std::string db_url;
    // JWT signing secret (HS256). Empty → 503 on auth.
    std::string jwt_secret;
};

// Build the Handler that cpp_http::Server::run() will dispatch to. Routes:
//   GET  /                          → static serve (SPA fallback to /index.html)
//   GET  /assets/*                  → static serve
//   POST /api/auth/login            → bcrypt verify + JWT mint (PRD §9)
//   GET  /api/health                → {status:"ok"} for Caddy healthcheck
//   anything else                   → 404 JSON
//
// Static files are resolved via static_resolve() and served via the
// cpp_http::Response.file_path sendfile path (server.cpp forwards that to
// sendfile(2) over the accepted fd).
cpp_http::Handler make_router(const RouterDeps& deps);

}  // namespace web
