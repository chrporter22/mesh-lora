#pragma once

#include <functional>
#include <string>

#include "cpp_http/parser.h"

namespace cpp_http {

// Handler receives the parsed request and produces a Response.
// Return false to close the connection (e.g. on protocol error after
// response has been written).
using Handler = std::function<Response(const Request&)>;

// liburing-based async HTTP/1.1 server loop.
//
// One Server instance per listening socket. Internally maintains a small
// state machine per accepted connection (READ → PARSE → WRITE → CLOSE).
//
// Real implementation lands when the first service wires its endpoints
// (apps/web in P1, apps/agent in P3). The stub here compiles but does
// nothing — its purpose is to lock the API surface so other services
// can target it.
class Server {
public:
    struct Options {
        std::string bind_addr = "0.0.0.0";
        uint16_t    port      = 8080;
        Handler     handler   = nullptr;
        size_t      max_connections = 1024;
    };

    explicit Server(Options opts);
    ~Server();

    // Blocking event loop. Returns when stop() is called.
    void run();

    // Signal the loop to exit. Safe to call from a signal handler context
    // only if documented as such — currently it sets an atomic and the loop
    // checks between iterations.
    void stop() noexcept;

private:
    struct Impl;
    Impl* impl_;
};

}  // namespace cpp_http
