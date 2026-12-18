#include "cpp_http/parser.h"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <stdexcept>

namespace cpp_http {

namespace {

// Limits. Sized for the dashboard use case (small JSON bodies, modest header
// counts). Anything bigger is rejected — these bounds are what protect us
// from resource exhaustion by a hostile peer.
constexpr size_t kMaxHeaderBytes   = 64 * 1024;
constexpr size_t kMaxBodyBytes     = 1  * 1024 * 1024;

std::string to_lower(std::string_view s) {
    std::string out(s);
    std::transform(out.begin(), out.end(), out.begin(),
                   [](unsigned char c) { return std::tolower(c); });
    return out;
}

std::string_view trim(std::string_view s) {
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.front()))) s.remove_prefix(1);
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back())))  s.remove_suffix(1);
    return s;
}

}  // namespace

Method method_from_string(std::string_view s) noexcept {
    if (s == "GET")     return Method::GET;
    if (s == "POST")    return Method::POST;
    if (s == "PUT")     return Method::PUT;
    if (s == "DELETE")  return Method::DELETE;
    if (s == "PATCH")   return Method::PATCH;
    if (s == "HEAD")    return Method::HEAD;
    if (s == "OPTIONS") return Method::OPTIONS;
    return Method::OTHER;
}

const char* method_to_string(Method m) noexcept {
    switch (m) {
        case Method::GET:     return "GET";
        case Method::POST:    return "POST";
        case Method::PUT:     return "PUT";
        case Method::DELETE:  return "DELETE";
        case Method::PATCH:   return "PATCH";
        case Method::HEAD:    return "HEAD";
        case Method::OPTIONS: return "OPTIONS";
        default:              return "OTHER";
    }
}

std::string Request::header(const std::string& name) const {
    auto it = headers.find(to_lower(name));
    return it == headers.end() ? std::string{} : it->second;
}

std::optional<std::string> Request::header_opt(const std::string& name) const {
    auto it = headers.find(to_lower(name));
    if (it == headers.end()) return std::nullopt;
    return it->second;
}

Parser::Parser() {
    request_ = Request{};
    state_   = State::REQ_LINE;
}

void Parser::reset() {
    buffer_.clear();
    request_ = Request{};
    state_   = State::REQ_LINE;
    content_length_ = 0;
    chunked_ = false;
}

ParseResult Parser::feed(const char* buf, size_t len) {
    ParseResult r;
    const size_t pre_append = buffer_.size();
    buffer_.append(buf, len);

    // Roll over automatically when a new request arrives on a keep-alive
    // connection. The previous request's bytes were already trimmed off the
    // buffer when we entered DONE; this just resets the request-scoped state.
    if (state_ == State::DONE) {
        reset();
    }

    // Request line.
    if (state_ == State::REQ_LINE) {
        auto eol = buffer_.find("\r\n");
        if (eol == std::string::npos) {
            if (buffer_.size() > kMaxHeaderBytes) {
                r.error = true;
                r.error_message = "request line too long";
                return r;
            }
            return r;
        }
        std::string_view line(buffer_.data(), eol);
        std::string_view method_str, rest;
        {
            size_t sp = line.find(' ');
            if (sp == std::string::npos) { r.error = true; r.error_message = "bad request line"; return r; }
            method_str = line.substr(0, sp);
            rest       = line.substr(sp + 1);
            size_t sp2 = rest.find(' ');
            if (sp2 == std::string::npos) { r.error = true; r.error_message = "bad request line"; return r; }
            std::string_view target = rest.substr(0, sp2);
            std::string_view ver    = trim(rest.substr(sp2 + 1));
            auto q = target.find('?');
            request_.path  = std::string(q == std::string_view::npos ? target : target.substr(0, q));
            request_.query = std::string(q == std::string_view::npos ? std::string_view{} : target.substr(q + 1));
            request_.version = std::string(ver);
        }
        request_.method = method_from_string(method_str);
        buffer_.erase(0, eol + 2);
        state_ = State::HEADERS;
    }

    // Headers.
    if (state_ == State::HEADERS) {
        while (true) {
            if (buffer_.size() > kMaxHeaderBytes) {
                r.error = true;
                r.error_message = "headers too large";
                return r;
            }
            auto eol = buffer_.find("\r\n");
            if (eol == 0) {
                buffer_.erase(0, 2);
                state_ = State::BODY;
                break;
            }
            if (eol == std::string::npos) return r;
            std::string_view line(buffer_.data(), eol);
            auto colon = line.find(':');
            if (colon == std::string_view::npos) { r.error = true; r.error_message = "bad header"; return r; }
            std::string key = to_lower(trim(line.substr(0, colon)));
            std::string val = std::string(trim(line.substr(colon + 1)));
            request_.headers[key] = val;
            if (key == "content-length") {
                try {
                    content_length_ = static_cast<size_t>(std::stoul(val));
                } catch (const std::invalid_argument& e) {
                    r.error = true;
                    r.error_message = std::string("bad content-length: ") + e.what();
                    return r;
                } catch (const std::out_of_range& e) {
                    r.error = true;
                    r.error_message = std::string("content-length out of range: ") + e.what();
                    return r;
                }
                if (content_length_ > kMaxBodyBytes) {
                    r.error = true;
                    r.error_message = "content-length exceeds body cap";
                    return r;
                }
            }
            if (key == "transfer-encoding" && val.find("chunked") != std::string::npos) {
                chunked_ = true;
            }
            buffer_.erase(0, eol + 2);
        }
    }

    // Body.
    if (state_ == State::BODY) {
        if (chunked_) {
            // Stub: real chunked decoder lands when first chunked client is
            // wired (P2 backtest progress uploads).
            r.error = true;
            r.error_message = "chunked transfer not yet supported";
            return r;
        }
        if (buffer_.size() < content_length_) return r;
        request_.body.assign(buffer_.data(), content_length_);
        buffer_.erase(0, content_length_);
        state_ = State::DONE;
    }

    if (state_ == State::DONE) {
        r.request  = request_;
        r.complete = true;
        // Bytes consumed from THIS feed's input. With keep-alive the
        // caller's next feed() will pick up whatever is left in buffer_
        // via the auto-reset path above; consumed tells the caller how
        // many of THIS call's bytes were absorbed (so a partial-parse
        // case is also well-defined).
        r.consumed = (pre_append + len) - buffer_.size();
    }
    return r;
}

ParseResult parse(const char* buf, size_t len) {
    Parser p;
    auto r = p.feed(buf, len);
    return r;
}

}  // namespace cpp_http
