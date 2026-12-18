#include "web/config.h"
#include "web/router.h"

#include "cpp_http/server.h"
#include "cpp_log/log.h"

#include <atomic>
#include <csignal>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <thread>

namespace {

std::atomic<bool>          g_running{true};
cpp_http::Server*          g_server = nullptr;

void on_signal(int) {
    g_running = false;
    if (g_server) g_server->stop();
}

const char* env_or(const char* key, const char* fallback) {
    const char* v = std::getenv(key);
    return (v && *v) ? v : fallback;
}

}  // namespace

int main() {
    std::signal(SIGINT,  on_signal);
    std::signal(SIGTERM, on_signal);

    const auto cfg = web::Config{};

    web::RouterDeps deps;
    deps.public_dir = cfg.public_dir;
    deps.db_url     = env_or("WEB_DB_URL", "");
    deps.jwt_secret = env_or("WEB_JWT_SECRET", "");

    cpp_log::info(web::kServiceName, "boot",
                  {
                      {"port",        std::to_string(cfg.port)},
                      {"public_dir",  deps.public_dir.string()},
                      {"db_configured", deps.db_url.empty() ? "no" : "yes"},
                      {"jwt_configured", deps.jwt_secret.empty() ? "no" : "yes"},
                  });

    cpp_http::Server::Options so;
    so.bind_addr = env_or("WEB_BIND_ADDR", "0.0.0.0");
    so.port      = cfg.port;
    so.handler   = web::make_router(deps);

    cpp_http::Server server(so);
    g_server = &server;

    try {
        server.run();
    } catch (const std::exception& e) {
        cpp_log::error(web::kServiceName, "fatal",
                       {{"error", e.what()}});
        return 1;
    }

    cpp_log::info(web::kServiceName, "shutdown", {});
    g_server = nullptr;
    return 0;
}
