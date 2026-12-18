#include "cpp_http/response.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <sstream>

namespace cpp_http {

namespace {

// ASCII-lowercase a string in place. Used so case-insensitive header
// comparisons don't allocate on every request.
std::string ascii_lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return std::tolower(c); });
    return s;
}

// JSON-escape a string per RFC 8259 §7. Matches the escape table used by
// cpp_log's structured logger so error bodies stay valid JSON.
std::string json_escape(std::string_view s) {
    std::string out;
    out.reserve(s.size() + 2);
    for (char c : s) {
        switch (c) {
            case '"':  out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b";  break;
            case '\f': out += "\\f";  break;
            case '\n': out += "\\n";  break;
            case '\r': out += "\\r";  break;
            case '\t': out += "\\t";  break;
            default:
                if (static_cast<unsigned char>(c) < 0x20) {
                    char buf[8];
                    std::snprintf(buf, sizeof(buf), "\\u%04x", c);
                    out += buf;
                } else {
                    out += c;
                }
        }
    }
    return out;
}

}  // namespace

std::string serialize(const Response& r) {
    std::ostringstream os;
    os << "HTTP/1.1 " << r.status << ' ' << r.reason << "\r\n";
    bool have_cl = false;
    for (const auto& [k, v] : r.headers) {
        os << k << ": " << v << "\r\n";
        // Headers are case-insensitive (RFC 7230 §3.2). Compare lowercase
        // so a caller-supplied "Content-Length" is detected as well as
        // our auto-added "content-length".
        if (ascii_lower(k) == "content-length") have_cl = true;
    }
    if (!have_cl && !r.file_path) {
        os << "Content-Length: " << r.body.size() << "\r\n";
    }
    os << "Connection: close\r\n";
    os << "\r\n";
    if (!r.file_path) os << r.body;
    return os.str();
}

Response json_ok(std::string body) {
    Response r;
    r.status = 200;
    r.reason = "OK";
    r.headers["Content-Type"] = "application/json";
    r.body   = std::move(body);
    return r;
}

Response json_error(int status, const std::string& reason, const std::string& message) {
    Response r;
    r.status = status;
    r.reason = reason;
    r.headers["Content-Type"] = "application/json";
    r.body   = std::string("{\"error\":\"") + json_escape(message) + "\"}";
    return r;
}

}  // namespace cpp_http
