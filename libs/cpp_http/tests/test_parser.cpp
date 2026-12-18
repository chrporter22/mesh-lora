#include "cpp_http/parser.h"

#include <cassert>
#include <cstdio>
#include <cstring>
#include <string>

namespace {

constexpr const char* kSimpleGet =
    "GET /foo HTTP/1.1\r\n"
    "Host: example.com\r\n"
    "User-Agent: test\r\n"
    "\r\n";

constexpr const char* kPostWithBody =
    "POST /api/auth/login HTTP/1.1\r\n"
    "Host: localhost\r\n"
    "Content-Type: application/json\r\n"
    "Content-Length: 21\r\n"
    "\r\n"
    "{\"u\":\"admin\",\"p\":\"x\"}";

constexpr const char* kTwoRequestsBackToBack =
    "GET /a HTTP/1.1\r\nHost: x\r\n\r\n"
    "GET /b HTTP/1.1\r\nHost: x\r\n\r\n";

int failures = 0;
#define EXPECT(cond)                                                          \
    do {                                                                       \
        if (!(cond)) {                                                         \
            std::fprintf(stderr, "FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); \
            ++failures;                                                        \
        }                                                                      \
    } while (0)

void test_simple_get() {
    cpp_http::Parser p;
    auto r = p.feed(kSimpleGet, std::strlen(kSimpleGet));
    EXPECT(r.complete);
    EXPECT(!r.error);
    EXPECT(r.request.method == cpp_http::Method::GET);
    EXPECT(r.request.path == "/foo");
    EXPECT(r.request.headers.at("host") == "example.com");
    EXPECT(r.request.header("HOST") == "example.com");  // case-insensitive
    EXPECT(r.request.body.empty());
}

void test_post_with_body() {
    cpp_http::Parser p;
    auto r = p.feed(kPostWithBody, std::strlen(kPostWithBody));
    EXPECT(r.complete);
    EXPECT(!r.error);
    EXPECT(r.request.method == cpp_http::Method::POST);
    EXPECT(r.request.path == "/api/auth/login");
    EXPECT(r.request.body == "{\"u\":\"admin\",\"p\":\"x\"}");
    EXPECT(r.request.header("content-type") == "application/json");
}

void test_two_requests_keep_alive() {
    cpp_http::Parser p;
    auto first = p.feed(kTwoRequestsBackToBack,
                         std::strlen(kTwoRequestsBackToBack));
    EXPECT(first.complete);
    EXPECT(first.request.path == "/a");

    // Second feed with empty buffer should NOT crash and NOT yield a
    // complete request. Then a fresh feed should parse /b.
    auto empty = p.feed("", 0);
    EXPECT(!empty.complete);

    auto second = p.feed(kTwoRequestsBackToBack + first.consumed,
                         std::strlen(kTwoRequestsBackToBack) - first.consumed);
    EXPECT(second.complete);
    EXPECT(second.request.path == "/b");
}

void test_oversized_body_rejected() {
    const std::string bad =
        "POST /x HTTP/1.1\r\nHost: x\r\nContent-Length: 999999999\r\n\r\n";
    cpp_http::Parser p;
    auto r = p.feed(bad.data(), bad.size());
    EXPECT(r.error);
    EXPECT(r.error_message.find("content-length") != std::string::npos);
}

void test_bad_content_length_rejected() {
    const std::string bad =
        "POST /x HTTP/1.1\r\nHost: x\r\nContent-Length: notanumber\r\n\r\n";
    cpp_http::Parser p;
    auto r = p.feed(bad.data(), bad.size());
    EXPECT(r.error);
    EXPECT(r.error_message.find("bad content-length") != std::string::npos);
}

void test_bad_request_line_rejected() {
    const std::string bad = "GARBAGE\r\nHost: x\r\n\r\n";
    cpp_http::Parser p;
    auto r = p.feed(bad.data(), bad.size());
    EXPECT(r.error);
}

}  // namespace

int main() {
    test_simple_get();
    test_post_with_body();
    test_two_requests_keep_alive();
    test_oversized_body_rejected();
    test_bad_content_length_rejected();
    test_bad_request_line_rejected();
    if (failures != 0) {
        std::fprintf(stderr, "%d test(s) failed\n", failures);
        return 1;
    }
    std::printf("cpp_http::Parser: all tests passed\n");
    return 0;
}
