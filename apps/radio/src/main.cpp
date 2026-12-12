#include "radio/config.h"
#include "cpp_log/log.h"

#include <cstdio>
#include <csignal>
#include <atomic>
#include <thread>
#include <chrono>

namespace {
std::atomic<bool> g_running{true};
void on_signal(int) { g_running = false; }
}  // namespace

int main() {
    std::signal(SIGINT, on_signal);
    std::signal(SIGTERM, on_signal);

    const auto cfg = radio::Config{};
    cpp_log::info(radio::kServiceName, "boot",
        {
            {"hat_uart",       cfg.hat_uart},
            {"hat_baud",       std::to_string(cfg.hat_baud)},
            {"gateway_socket", cfg.gateway_socket},
            {"channel",        std::to_string(cfg.channel)},
        });

    // Stub loop. Real implementation:
    //   1. open UART to HAT
    //   2. send AT setup commands (mode, sync word, channel, SF, BW, power)
    //   3. enter liburing-driven event loop:
    //        - on HAT UART readable: parse AT response / frame
    //        - on each complete frame: decrypt + verify + write to Postgres
    //                                   + emit JSON envelope to gateway socket
    //   4. pull channel PSK from Vault at startup
    while (g_running.load()) {
        // Placeholder. Replace with liburing event loop.
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }

    cpp_log::info(radio::kServiceName, "shutdown", {});
    return 0;
}
