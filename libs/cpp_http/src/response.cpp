#include "cpp_http/response.h"

#include <sstream>

namespace cpp_http {

std::string serialize(const Response& r) {
    std::ostringstream os;
    os << "HTTP/1.1 " << r.status << ' ' << r.reason << "\r\n";
    bool have_cl = false;
    for (const auto& [k, v] : r.headers) {
        os << k << ": " << v << "\r\n";
        if (k == "content-length") have_cl = true;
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
    r.body   = std::string("{\"error\":\"") + message + "\"}";
    return r;
}

}  // namespace cpp_http
