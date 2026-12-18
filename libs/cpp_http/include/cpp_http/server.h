#pragma once

#include <functional>
#include <string>

#include "cpp_http/parser.h"

namespace cpp_http {

// Handler receives the parsed request and produces a Response.
// Return false to close the connection (e.g. on protocol error after
// response has been written).
using Handler = std::function<Response(const Request&)>;

// Threaded HTTP/1.1 server.
//
// One Server instance per listening socket. The run() loop blocks on
// accept(2); each accepted fd is handed to a detached std::thread that
// drives a per-connection state machine (READ → PARSE → WRITE → CLOSE)
// with blocking recv(2)/sendfile(2)/send(2). Connections are kept alive
// across requests until the client closes, the parser rejects input, or
// the configured max_requests is hit.
//
// P1 deployment is single-user LAN (≤5 concurrent); threaded IO is plenty.
// liburing-based async loop is a planned replacement once traffic patterns
// justify it (see .ai/decisions/lorawan-mesh/2026-12-09-1946 step 6).
class Server {
public:
    struct Options {
        std::string bind_addr = "0.0.0.0";
        uint16_t    port      = 8080;
        Handler     handler   = nullptr;
        size_t      max_connections     = 1024;
        size_t      max_requests_per_conn = 1000;
    };

    explicit Server(Options opts);
    ~Server();

    // Blocking event loop. Returns when stop() is called. The listening
    // socket is opened inside run(); bind failure throws std::runtime_error.
    void run();

    // Signal the loop to exit. Safe to call from a signal handler context
    // (sets an atomic; loop checks between iterations).
    void stop() noexcept;

    // For tests: run one connection to completion on the calling thread,
    // using the configured handler. Returns the serialized response bytes
    // written to fd_out. Lets integration tests drive the routing layer
    // without opening a real socket.
    static std::string run_one(Handler h,
                               const std::string& request_bytes);

private:
    struct Impl;
    Impl* impl_;
};

}  // namespace cpp_http
