#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>

namespace cpp_http {

enum class Method {
    GET, POST, PUT, DELETE, PATCH, HEAD, OPTIONS, OTHER,
};

Method method_from_string(std::string_view s) noexcept;
const char* method_to_string(Method m) noexcept;

struct Request {
    Method                                method = Method::GET;
    std::string                           path;
    std::string                           query;
    std::string                           version;     // "HTTP/1.1"
    std::map<std::string, std::string>    headers;     // lowercase keys
    std::string                           body;

    // Convenience accessors.
    std::string header(const std::string& name) const;  // case-insensitive
    std::optional<std::string> header_opt(const std::string& name) const;
};

struct Response {
    int                                    status = 200;
    std::string                            reason = "OK";
    std::map<std::string, std::string>     headers;
    std::string                            body;
    std::optional<std::string>             file_path;  // sendfile(2) target
};

// Result of a single parse() call. `consumed` is the number of bytes of the
// input buffer that were consumed by this request; if the request is
// complete, `consumed` == input.size(); if not, the caller should buffer
// more bytes and call parse() again.
struct ParseResult {
    Request    request;
    size_t     consumed = 0;
    bool       complete = false;
    bool       error    = false;
    std::string error_message;
};

// Streaming parser. Holds internal state between calls. One instance per
// connection (the async server loop keeps a parser per accepted fd).
class Parser {
public:
    Parser();

    // Feed `buf` (size `len`) into the parser. Returns a ParseResult; if
    // complete == true the request is ready; if error == true the connection
    // should be closed. If neither, the caller should buffer the partial
    // request and call feed() again when more bytes arrive.
    ParseResult feed(const char* buf, size_t len);

    void reset();

private:
    enum class State {
        REQ_LINE, HEADERS, BODY, DONE,
    };
    State              state_ = State::REQ_LINE;
    std::string        buffer_;
    Request            request_;
    size_t             content_length_ = 0;
    bool               chunked_ = false;
};

// One-shot parse of a complete request. Used by tests.
ParseResult parse(const char* buf, size_t len);

}  // namespace cpp_http
