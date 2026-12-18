#include "web/static_serve.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <map>
#include <string>
#include <string_view>
#include <utility>

namespace web {

namespace {

bool is_hex(char c) {
    return (c >= '0' && c <= '9') ||
           (c >= 'a' && c <= 'f') ||
           (c >= 'A' && c <= 'F');
}

int hex_val(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return 10 + c - 'a';
    return 10 + c - 'A';
}

const std::map<std::string, std::string>& mime_map() {
    static const std::map<std::string, std::string> m = {
        {".html",  "text/html; charset=utf-8"},
        {".htm",   "text/html; charset=utf-8"},
        {".js",    "application/javascript; charset=utf-8"},
        {".mjs",   "application/javascript; charset=utf-8"},
        {".css",   "text/css; charset=utf-8"},
        {".json",  "application/json; charset=utf-8"},
        {".svg",   "image/svg+xml"},
        {".png",   "image/png"},
        {".jpg",   "image/jpeg"},
        {".jpeg",  "image/jpeg"},
        {".gif",   "image/gif"},
        {".webp",  "image/webp"},
        {".ico",   "image/x-icon"},
        {".woff",  "font/woff"},
        {".woff2", "font/woff2"},
        {".ttf",   "font/ttf"},
        {".map",   "application/json; charset=utf-8"},
        {".txt",   "text/plain; charset=utf-8"},
        {".md",    "text/markdown; charset=utf-8"},
    };
    return m;
}

}  // namespace

bool url_decode(std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size(); ++i) {
        char c = s[i];
        if (c == '%') {
            if (i + 2 >= s.size()) return false;
            if (!is_hex(s[i + 1]) || !is_hex(s[i + 2])) return false;
            out.push_back(static_cast<char>(
                (hex_val(s[i + 1]) << 4) | hex_val(s[i + 2])));
            i += 2;
        } else {
            out.push_back(c);
        }
    }
    s = std::move(out);
    return true;
}

std::string mime_for(const std::filesystem::path& file) {
    std::string ext = file.extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(),
                   [](unsigned char c) { return std::tolower(c); });
    auto& m = mime_map();
    auto it = m.find(ext);
    if (it != m.end()) return it->second;
    return "application/octet-stream";
}

bool static_resolve(const std::filesystem::path& public_dir,
                    const std::string& url_path,
                    std::filesystem::path& out_file,
                    std::string& out_mime) {
    // 1. URL-decode.
    std::string decoded = url_path;
    if (!url_decode(decoded)) return false;

    // 2. Reject control characters, NULL, '..' anywhere, leading '.'
    if (decoded.find('\0') != std::string::npos) return false;
    if (decoded.find("..") != std::string::npos) return false;
    // Reject any segment starting with '.' (e.g. ".git", ".env")
    // — these are dev-only and we never want to serve them.
    size_t i = 0;
    while (i < decoded.size()) {
        size_t next = decoded.find('/', i);
        if (next == std::string::npos) next = decoded.size();
        if (next > i && decoded[i] == '.') return false;
        i = next + 1;
    }

    // 3. Default "/" to "/index.html".
    if (decoded.empty() || decoded == "/" ||
        (decoded.size() == 1 && decoded[0] == '/')) {
        decoded = "/index.html";
    }

    // 4. Resolve and verify the path is inside public_dir.
    std::filesystem::path rel(decoded.substr(1));  // drop leading '/'
    std::filesystem::path abs = public_dir / rel;
    std::error_code       ec;
    auto canon = std::filesystem::weakly_canonical(abs, ec);
    if (ec) return false;

    auto canon_root = std::filesystem::weakly_canonical(public_dir, ec);
    if (ec) return false;

    // Verify canon is canon_root or a descendant.
    auto it_root = canon_root.begin();
    auto it_p    = canon.begin();
    for (; it_root != canon_root.end(); ++it_root, ++it_p) {
        if (it_p == canon.end()) return false;       // root longer than path
        if (*it_root != *it_p) return false;
    }

    // 5. Must be a regular file.
    if (!std::filesystem::is_regular_file(canon, ec)) return false;

    out_file = canon;
    out_mime = mime_for(canon);
    return true;
}

}  // namespace web
