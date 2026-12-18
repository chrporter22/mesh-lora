#include "web/router.h"
#include "cpp_http/server.h"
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

void test_health_route() {
    web::RouterDeps deps;  // empty — /api/health needs no DB
    auto handler = web::make_router(deps);

    constexpr const char* req =
        "GET /api/health HTTP/1.1\r\nHost: x\r\n\r\n";
    std::string resp = cpp_http::Server::run_one(handler, req);
    EXPECT(resp.find("200") != std::string::npos);
    EXPECT(resp.find("\"status\":\"ok\"") != std::string::npos);
}

void test_health_rejects_post() {
    web::RouterDeps deps;
    auto handler = web::make_router(deps);

    constexpr const char* req =
        "POST /api/health HTTP/1.1\r\nHost: x\r\nContent-Length: 0\r\n\r\n";
    std::string resp = cpp_http::Server::run_one(handler, req);
    EXPECT(resp.find("405") != std::string::npos);
    EXPECT(resp.find("Allow: GET") != std::string::npos);
}

void test_login_without_deps_returns_503() {
    web::RouterDeps deps;  // no db_url, no jwt_secret
    auto handler = web::make_router(deps);

    constexpr const char* req =
        "POST /api/auth/login HTTP/1.1\r\n"
        "Host: x\r\n"
        "Content-Type: application/json\r\n"
        "Content-Length: 27\r\n"
        "\r\n"
        "{\"username\":\"a\",\"password\":\"b\"}";
    std::string resp = cpp_http::Server::run_one(handler, req);
    EXPECT(resp.find("503") != std::string::npos);
}

void test_login_get_returns_405() {
    web::RouterDeps deps;
    auto handler = web::make_router(deps);

    constexpr const char* req =
        "GET /api/auth/login HTTP/1.1\r\nHost: x\r\n\r\n";
    std::string resp = cpp_http::Server::run_one(handler, req);
    EXPECT(resp.find("405") != std::string::npos);
}

void test_unknown_route_returns_404() {
    web::RouterDeps deps;
    auto handler = web::make_router(deps);

    constexpr const char* req =
        "GET /no/such/path HTTP/1.1\r\nHost: x\r\n\r\n";
    std::string resp = cpp_http::Server::run_one(handler, req);
    // Without public_dir pointing at a real index.html, SPA fallback fails
    // and we get 404. With a default-empty public_dir the resolver returns
    // false → 404.
    EXPECT(resp.find("404") != std::string::npos);
}

}  // namespace

int main() {
    test_health_route();
    test_health_rejects_post();
    test_login_without_deps_returns_503();
    test_login_get_returns_405();
    test_unknown_route_returns_404();
    if (failures != 0) {
        std::fprintf(stderr, "%d test(s) failed\n", failures);
        return 1;
    }
    std::printf("web::router: all tests passed\n");
    return 0;
}