#include "cpp_ws/handshake.h"

#include <openssl/sha.h>
#include <openssl/bio.h>
#include <openssl/evp.h>
#include <openssl/buffer.h>

#include <cstring>

namespace cpp_ws {

namespace {

std::string base64_encode(const unsigned char* data, size_t len) {
    BIO* b64 = BIO_new(BIO_f_base64());
    BIO_set_flags(b64, BIO_FLAGS_BASE64_NO_NL);
    BIO* mem = BIO_new(BIO_s_mem());
    b64 = BIO_push(b64, mem);
    BIO_write(b64, data, static_cast<int>(len));
    BIO_flush(b64);
    BUF_MEM* bptr = nullptr;
    BIO_get_mem_ptr(b64, &bptr);
    std::string out(bptr->data, bptr->length);
    BIO_free_all(b64);
    return out;
}

}  // namespace

std::string accept_key(const std::string& client_key) {
    static constexpr const char* kMagic = "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";
    std::string concat = client_key + kMagic;
    unsigned char hash[SHA_DIGEST_LENGTH];
    SHA1(reinterpret_cast<const unsigned char*>(concat.data()), concat.size(), hash);
    return base64_encode(hash, SHA_DIGEST_LENGTH);
}

std::optional<cpp_http::Response> build_upgrade_response(const cpp_http::Request& req) {
    auto upgrade = req.header_opt("Upgrade");
    auto conn    = req.header_opt("Connection");
    auto key     = req.header_opt("Sec-WebSocket-Key");
    auto ver     = req.header_opt("Sec-WebSocket-Version");

    if (!upgrade || !conn || !key || !ver) return std::nullopt;
    if (*upgrade != "websocket")            return std::nullopt;
    if (ver->find("13") == std::string::npos) return std::nullopt;

    cpp_http::Response r;
    r.status = 101;
    r.reason = "Switching Protocols";
    r.headers["Upgrade"]               = "websocket";
    r.headers["Connection"]            = "Upgrade";
    r.headers["Sec-WebSocket-Accept"]  = accept_key(*key);
    return r;
}

}  // namespace cpp_ws
