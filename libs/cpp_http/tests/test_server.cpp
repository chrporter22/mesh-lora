#include "cpp_http/server.h"
#include "cpp_http/parser.h"
#include "cpp_http/response.h"

#include <cstdio>
#include <string>

namespace {

int failures = 0;
#define EXPECT(cond)                                                          \
    do {                                                                       \
        if (!(cond)) {                                                         \
            std::fprintf(stderr, "FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); \
            ++failures;                                                        \
        }                                                                      \
    } while (0)

void test_run_one_simple_get() {
    auto handler = [](const cpp_http::Request& req) -> cpp_http::Response {
        if (req.path == "/foo") {
            return cpp_http::json_ok(R"({"hello":"foo"})");
        }
        return cpp_http::json_error(404, "Not Found", "");
    };

    constexpr const char* request =
        "GET /foo HTTP/1.1\r\n"
        "Host: x\r\n"
        "\r\n";

    std::string resp = cpp_http::Server::run_one(handler, request);
    EXPECT(!resp.empty());
    EXPECT(resp.find("200") != std::string::npos);
    EXPECT(resp.find("hello") != std::string::npos);
}

void test_run_one_post_login() {
    auto handler = [](const cpp_http::Request& req) -> cpp_http::Response {
        if (req.path == "/api/auth/login" && req.method == cpp_http::Method::POST) {
            return cpp_http::json_error(401, "Unauthorized", "no DB configured");
        }
        return cpp_http::json_error(404, "Not Found", "");
    };

    constexpr const char* request =
        "POST /api/auth/login HTTP/1.1\r\n"
        "Host: x\r\n"
        "Content-Length: 0\r\n"
        "\r\n";

    std::string resp = cpp_http::Server::run_one(handler, request);
    EXPECT(resp.find("401") != std::string::npos);
    EXPECT(resp.find("no DB") != std::string::npos);
}

void test_run_one_rejects_malformed_input() {
    auto handler = [](const cpp_http::Request&) -> cpp_http::Response {
        return cpp_http::json_ok("{}");
    };

    // Missing \r\n at end — incomplete request.
    constexpr const char* request = "GET /foo HTTP/1.1\r\nHost: x\r\n";

    std::string resp = cpp_http::Server::run_one(handler, request);
    // Should get a 400 error about incomplete request.
    EXPECT(resp.find("400") != std::string::npos);
}

}  // namespace

int main() {
    test_run_one_simple_get();
    test_run_one_post_login();
    test_run_one_rejects_malformed_input();
    if (failures != 0) {
        std::fprintf(stderr, "%d test(s) failed\n", failures);
        return 1;
    }
    std::printf("cpp_http::Server: all tests passed\n");
    return 0;
}