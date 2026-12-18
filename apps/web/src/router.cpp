#include "web/router.h"

#include "web/auth.h"
#include "web/config.h"
#include "web/static_serve.h"

#include "cpp_http/response.h"
#include "cpp_log/log.h"

namespace web {

namespace {

cpp_http::Response method_not_allowed(const std::string& allow) {
    auto r = cpp_http::json_error(405, "Method Not Allowed",
                                  "use " + allow);
    r.headers["Allow"] = allow;
    return r;
}

cpp_http::Response not_found() {
    return cpp_http::json_error(404, "Not Found", "");
}

cpp_http::Response service_unavailable(const std::string& msg) {
    return cpp_http::json_error(503, "Service Unavailable", msg);
}

cpp_http::Response ok_json(const std::string& body) {
    cpp_http::Response r;
    r.status = 200;
    r.reason = "OK";
    r.headers["Content-Type"] = "application/json; charset=utf-8";
    r.body = body;
    return r;
}

cpp_http::Response serve_static(const std::filesystem::path& public_dir,
                                const std::string& path) {
    std::filesystem::path file;
    std::string           mime;
    if (!static_resolve(public_dir, path, file, mime)) {
        // SPA fallback: any GET path that doesn't resolve to a file
        // becomes /index.html so client-side routes work. Excludes API
        // paths (those already returned 404 above).
        if (!static_resolve(public_dir, "/index.html", file, mime)) {
            return not_found();
        }
    }
    cpp_http::Response r;
    r.status = 200;
    r.reason = "OK";
    r.headers["Content-Type"]   = mime;
    r.headers["Cache-Control"]  = "no-cache";
    r.file_path = file;
    return r;
}

}  // namespace

cpp_http::Handler make_router(const RouterDeps& deps) {
    return [deps](const cpp_http::Request& req) -> cpp_http::Response {
        const std::string path = req.path;
        const std::string method = cpp_http::method_to_string(req.method);

        // /api/health — no auth, no DB, no JWT. Used by Caddy's healthcheck.
        if (path == "/api/health") {
            if (req.method != cpp_http::Method::GET) {
                return method_not_allowed("GET");
            }
            return ok_json(R"({"status":"ok"})");
        }

        // /api/auth/login — bcrypt + JWT. Handled by auth.cpp.
        if (path == "/api/auth/login") {
            if (req.method != cpp_http::Method::POST) {
                return method_not_allowed("POST");
            }
            if (deps.db_url.empty() || deps.jwt_secret.empty()) {
                cpp_log::warn(kServiceName, "auth_unconfigured",
                              {{"reason", "db_url_or_jwt_secret_empty"}});
                return service_unavailable("auth not configured");
            }
            return handle_login(deps.db_url, deps.jwt_secret, req.body);
        }

        // GET / and GET /assets/* and GET /favicon.ico → static serve.
        // SPA fallback is handled inside serve_static().
        if (req.method == cpp_http::Method::GET) {
            if (path == "/" ||
                path.rfind("/assets/", 0) == 0 ||
                path == "/favicon.ico" ||
                path == "/index.html" ||
                path == "/robots.txt") {
                return serve_static(deps.public_dir, path);
            }
            // SPA fallback for any other GET path: serve /index.html.
            return serve_static(deps.public_dir, path);
        }

        return not_found();
    };
}

}  // namespace web
