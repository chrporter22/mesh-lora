#include "gateway/config.h"
#include "cpp_log/log.h"

#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <thread>

namespace {
std::atomic<bool> g_running{true};
void on_signal(int) { g_running = false; }
}  // namespace

int main() {
    std::signal(SIGINT, on_signal);
    std::signal(SIGTERM, on_signal);

    const auto cfg = gateway::Config{};
    cpp_log::info(gateway::kServiceName, "boot",
        {
            {"port",         std::to_string(cfg.port)},
            {"radio_socket", cfg.radio_socket},
        });

    // Stub loop. Real implementation:
    //   1. listen on cfg.port (Caddy fronts 443 → cfg.port internally)
    //   2. open Postgres LISTEN on the four channels
    //   3. open Unix-socket connection to apps/radio
    //   4. liburing event loop:
    //        - on TCP accept: WS upgrade + JWT verify → add to broadcast set
    //        - on Postgres NOTIFY: build envelope, broadcast
    //        - on Unix-socket read: parse envelope, broadcast
    //        - on WS frame from client: ping/pong, ignore (server-driven)
    while (g_running.load()) {
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }

    cpp_log::info(gateway::kServiceName, "shutdown", {});
    return 0;
}
