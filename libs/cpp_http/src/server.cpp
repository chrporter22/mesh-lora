#include "cpp_http/server.h"

#include "cpp_http/response.h"

#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/sendfile.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

#include <atomic>
#include <cerrno>
#include <cstring>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

namespace cpp_http {

struct Server::Impl {
    Options              opts;
    std::atomic<bool>    running{false};
    int                  listen_fd = -1;
};

namespace {

// RAII close.
struct FdGuard {
    int fd;
    explicit FdGuard(int f) : fd(f) {}
    ~FdGuard() { if (fd >= 0) ::close(fd); }
    FdGuard(const FdGuard&) = delete;
    FdGuard& operator=(const FdGuard&) = delete;
};

// Write exactly `len` bytes from `buf` to fd, looping on partial writes and
// EINTR. Returns false on any non-recoverable error. MSG_NOSIGNAL keeps the
// server alive when the client closes mid-response.
bool write_all(int fd, const void* buf, size_t len) {
    const char* p = static_cast<const char*>(buf);
    while (len > 0) {
        ssize_t n = ::send(fd, p, len, MSG_NOSIGNAL);
        if (n > 0) {
            p   += n;
            len -= static_cast<size_t>(n);
            continue;
        }
        if (n < 0 && errno == EINTR) continue;
        return false;
    }
    return true;
}

// HTTP/1.1 default is keep-alive. Connection: close forces it off.
// HTTP/1.0 default is close unless Connection: keep-alive.
bool should_keep_alive(const Request& r) {
    auto conn = r.header_opt("connection");
    std::string v = conn ? *conn : "";
    if (!v.empty()) {
        // explicit overrides
        if (v == "close") return false;
        if (v == "keep-alive") return true;
    }
    return r.version == "HTTP/1.1";
}

// Open a file for sendfile. Returns fd (>= 0) on success, -1 on failure.
int open_for_sendfile(const std::string& path) {
    int fd = ::open(path.c_str(), O_RDONLY);
    if (fd < 0) return -1;
    // sendfile() refuses to send from a non-regular file. Reject early.
    struct stat st{};
    if (::fstat(fd, &st) < 0) { ::close(fd); return -1; }
    if (!S_ISREG(st.st_mode)) { ::close(fd); return -1; }
    return fd;
}

// Write the HTTP status line + headers for a Response. If file_path is
// set, Content-Length reflects the on-disk file size and `out_content_fd`
// is filled with the opened fd for the subsequent sendfile() call. Caller
// must close the returned fd.
bool write_head(int fd,
                const Response& resp,
                size_t body_bytes,
                int& out_content_fd) {
    out_content_fd = -1;
    std::string head = "HTTP/1.1 " + std::to_string(resp.status) + " " +
                       resp.reason + "\r\n";
    // If a file is being served, override Content-Length to the file size.
    bool         served_from_file = resp.file_path.has_value();
    std::string  cl               = std::to_string(body_bytes);
    if (served_from_file) {
        out_content_fd = open_for_sendfile(*resp.file_path);
        if (out_content_fd < 0) return false;
        struct stat st{};
        if (::fstat(out_content_fd, &st) < 0) {
            ::close(out_content_fd); out_content_fd = -1; return false;
        }
        cl = std::to_string(st.st_size);
    }
    head += "Content-Length: " + cl + "\r\n";
    head += "Connection: keep-alive\r\n";
    for (const auto& [k, v] : resp.headers) {
        head += k + ": " + v + "\r\n";
    }
    head += "\r\n";
    if (!write_all(fd, head.data(), head.size())) {
        if (out_content_fd >= 0) { ::close(out_content_fd); out_content_fd = -1; }
        return false;
    }
    return true;
}

// Per-connection loop. Drives one Parser instance, dispatches each complete
// request to opts.handler, writes the serialized response. Closes the
// connection on parser error, handler-write failure, or explicit
// Connection: close. Caps at opts.max_requests_per_conn as a safety limit.
//
// If opts.handler's Response has `file_path` set, the body bytes are sent
// directly via sendfile(2); the response is otherwise framed through
// write_all().
void handle_connection(int fd, Server::Options opts) {
    Parser parser;
    std::vector<char> scratch(8 * 1024);
    size_t requests_handled = 0;
    bool   keep_alive = true;

    while (keep_alive && requests_handled < opts.max_requests_per_conn) {
        bool got_one = false;
        while (!got_one) {
            ssize_t n = ::recv(fd, scratch.data(), scratch.size(), 0);
            if (n == 0) return;                            // client closed
            if (n < 0) {
                if (errno == EINTR) continue;
                return;                                    // RST or fatal
            }
            auto r = parser.feed(scratch.data(),
                                 static_cast<size_t>(n));
            if (r.error) {
                auto resp = json_error(400, "Bad Request", r.error_message);
                write_all(fd, resp.body.data(), resp.body.size());
                return;
            }
            if (!r.complete) continue;                     // need more bytes

            auto resp = opts.handler(r.request);
            // Split framing: when file_path is set, headers go through
            // write_head() and the file body goes via sendfile(). When
            // file_path is empty, the whole response is serialized into
            // a single buffer and written with write_all().
            if (resp.file_path.has_value()) {
                int content_fd = -1;
                if (!write_head(fd, resp, resp.body.size(), content_fd)) {
                    if (content_fd >= 0) ::close(content_fd);
                    return;
                }
                if (content_fd >= 0) {
                    struct stat st{};
                    if (::fstat(content_fd, &st) == 0 && st.st_size > 0) {
                        off_t offset = 0;
                        while (offset < st.st_size) {
                            ssize_t s = ::sendfile(fd, content_fd,
                                                   &offset, st.st_size - offset);
                            if (s < 0) {
                                if (errno == EINTR) continue;
                                ::close(content_fd);
                                return;
                            }
                            if (s == 0) break;
                        }
                    }
                    ::close(content_fd);
                }
            } else {
                std::string body = serialize(resp);
                if (!write_all(fd, body.data(), body.size())) return;
            }
            requests_handled += 1;
            got_one = true;
            if (!should_keep_alive(r.request)) keep_alive = false;
            // Parser auto-resets on the next feed() when state_ == DONE.
        }
    }
}

int open_listen(const std::string& bind_addr, uint16_t port) {
    int fd = ::socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) throw std::runtime_error("socket() failed");
    int yes = 1;
    ::setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes));

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port   = htons(port);
    if (::inet_pton(AF_INET, bind_addr.c_str(), &addr.sin_addr) != 1) {
        ::close(fd);
        throw std::runtime_error("inet_pton() failed for " + bind_addr);
    }
    if (::bind(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) < 0) {
        int e = errno;
        ::close(fd);
        throw std::runtime_error(
            "bind() failed: " + std::string(std::strerror(e)));
    }
    if (::listen(fd, 64) < 0) {
        int e = errno;
        ::close(fd);
        throw std::runtime_error(
            "listen() failed: " + std::string(std::strerror(e)));
    }
    return fd;
}

}  // namespace

Server::Server(Options opts) : impl_(new Impl{std::move(opts), {}}) {}
Server::~Server() {
    if (impl_->listen_fd >= 0) ::close(impl_->listen_fd);
    delete impl_;
}

void Server::stop() noexcept { impl_->running.store(false); }

void Server::run() {
    impl_->running.store(true);
    impl_->listen_fd = open_listen(impl_->opts.bind_addr, impl_->opts.port);

    while (impl_->running.load()) {
        sockaddr_in peer{};
        socklen_t   plen = sizeof(peer);
        int         cfd  = ::accept(impl_->listen_fd,
                                    reinterpret_cast<sockaddr*>(&peer),
                                    &plen);
        if (cfd < 0) {
            if (errno == EINTR) continue;
            if (errno == EAGAIN || errno == EWOULDBLOCK) continue;
            if (!impl_->running.load()) break;
            return;
        }
        // Detached thread per connection. P1 traffic is single-user LAN
        // (≤5 concurrent); the liburing async loop is the planned
        // replacement when this assumption breaks (see PRD §4).
        std::thread t(handle_connection, cfd, impl_->opts);
        t.detach();
    }
}

std::string Server::run_one(Handler h, const std::string& request_bytes) {
    // For tests: drive the handler synchronously without a real socket.
    // Same parse/dispatch/serialize path as a real connection, minus the
    // recv/send loop. Lets integration tests verify routing + framing
    // without opening a listening socket.
    if (!h) throw std::runtime_error("run_one: handler is null");

    Parser parser;
    auto   r = parser.feed(request_bytes.data(), request_bytes.size());
    if (r.error) return serialize(json_error(400, "Bad Request", r.error_message));
    if (!r.complete) {
        return serialize(json_error(400, "Bad Request", "incomplete request"));
    }
    return serialize(h(r.request));
}

}  // namespace cpp_http
