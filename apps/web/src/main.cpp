#include "web/config.h"
#include "cpp_log/log.h"

#include <cstdio>
#include <csignal>
#include <atomic>
#include <thread>

namespace {
std::atomic<bool> g_running{true};
void on_signal(int) { g_running = false; }
}  // namespace

int main() {
    std::signal(SIGINT, on_signal);
    std::signal(SIGTERM, on_signal);

    const auto cfg = web::Config{};
    cpp_log::info(web::kServiceName, "boot",
        {
            {"port",       std::to_string(cfg.port)},
            {"public_dir", cfg.public_dir.string()},
        });

    // Stub loop. Real implementation:
    //   1. listen on cfg.port
    //   2. liburing event loop:
    //        - on accept: parse request, route:
    //            - GET /assets/* or /favicon.ico or / -> static_serve
    //            - POST /api/auth/login -> auth::handle_login
    //            - POST /api/auth/refresh -> auth::handle_refresh
    //            - GET  /api/settings -> settings::get
    //            - PUT  /api/settings -> settings::put
    //            - POST /api/backtest/start -> backtest::start
    //            - POST /api/backtest/cancel -> backtest::cancel
    //            - POST /api/models/<ver>/promote -> models::promote
    //            - GET  /api/notifications/settings -> notifications::get
    //            - PUT  /api/notifications/settings -> notifications::put
    while (g_running.load()) {
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }

    cpp_log::info(web::kServiceName, "shutdown", {});
    return 0;
}
