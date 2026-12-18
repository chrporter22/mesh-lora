#include "cpp_http/response.h"

#include <cassert>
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

void test_json_ok_serializes_content_length() {
    auto r = cpp_http::json_ok("{}");
    auto out = cpp_http::serialize(r);
    EXPECT(out.find("Content-Length: 2") != std::string::npos);
    EXPECT(out.find("Content-Type: application/json") != std::string::npos);
    EXPECT(out.find("{}") != std::string::npos);
}

void test_json_ok_recognizes_capitalized_content_length() {
    // If a caller sets headers["Content-Length"] themselves, serialize
    // must NOT also auto-add a second one (the original bug).
    cpp_http::Response r;
    r.status = 200;
    r.reason = "OK";
    r.headers["Content-Length"] = "10";
    r.headers["Content-Type"]   = "text/plain";
    r.body = "0123456789";
    auto out = cpp_http::serialize(r);
    // Count occurrences of "Content-Length:" — must be exactly one.
    size_t count = 0;
    size_t pos = 0;
    while ((pos = out.find("Content-Length:", pos)) != std::string::npos) {
        ++count;
        ++pos;
    }
    EXPECT(count == 1);
}

void test_json_error_escapes_quote() {
    auto r = cpp_http::json_error(401, "Unauthorized",
                                  R"(bad "creds")");
    auto out = cpp_http::serialize(r);
    // Must be valid JSON: the embedded quote must be backslash-escaped.
    EXPECT(out.find(R"(bad \"creds\")") != std::string::npos);
    // Sanity: no bare "creds"" pattern would break parsing.
    EXPECT(out.find(R"("creds")") == std::string::npos);
}

void test_json_error_escapes_control_chars() {
    auto r = cpp_http::json_error(500, "Internal",
                                  std::string("line1\nline2\tend"));
    auto out = cpp_http::serialize(r);
    EXPECT(out.find("line1\\nline2\\tend") != std::string::npos);
}

}  // namespace

int main() {
    test_json_ok_serializes_content_length();
    test_json_ok_recognizes_capitalized_content_length();
    test_json_error_escapes_quote();
    test_json_error_escapes_control_chars();
    if (failures != 0) {
        std::fprintf(stderr, "%d test(s) failed\n", failures);
        return 1;
    }
    std::printf("cpp_http::response: all tests passed\n");
    return 0;
}
