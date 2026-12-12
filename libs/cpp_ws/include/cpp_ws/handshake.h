#pragma once

#include <optional>
#include <string>

#include "cpp_http/parser.h"

namespace cpp_ws {

// Compute the Sec-WebSocket-Accept value from the client's Sec-WebSocket-Key.
// RFC 6455 §4.2.2. Magic GUID: "258EAFA5-E914-47DA-95CA-C5AB0DC85B11".
std::string accept_key(const std::string& client_key);

// Decide whether an HTTP request is a valid WebSocket upgrade request and
// build the response headers. Returns nullopt if the request is not a
// valid WS handshake.
//
// Real implementation lands when apps/gateway wires up.
std::optional<cpp_http::Response> build_upgrade_response(const cpp_http::Request& req);

}  // namespace cpp_ws
