#pragma once

#include <filesystem>
#include <string>

namespace web {

// Resolve a request path under public_dir and return the absolute file path
// plus the Content-Type to send. Returns false if the path is malformed or
// would escape public_dir (e.g. "../etc/passwd" or "%2e%2e/foo").
//
// Rules (PRD §4 static serve contract):
//   1. URL-decode the path (handle %xx and + for query, but only %xx in path).
//   2. Reject any segment starting with "." or any ".." anywhere.
//   3. Default "/" to "/index.html".
//   4. Append the path under public_dir, call std::filesystem::weakly_canonical,
//      and verify the resolved path is inside public_dir.
//   5. MIME map for .html .htm .js .mjs .css .json .svg .png .jpg .jpeg .gif
//      .ico .woff .woff2 .ttf .map .txt .webp. Unknown extensions return
//      application/octet-stream.
bool static_resolve(const std::filesystem::path& public_dir,
                    const std::string& url_path,
                    std::filesystem::path& out_file,
                    std::string& out_mime);

// URL-decode a path segment (in-place). Returns false on malformed input
// (e.g. truncated %xx, non-hex digit after %). Spaces stay spaces; '+' stays
// '+' in path components (per RFC 3986 §3.3, '+' is reserved).
bool url_decode(std::string& s);

// Find the MIME type for a file path based on its extension. Falls back to
// application/octet-stream for unknown extensions.
std::string mime_for(const std::filesystem::path& file);

}  // namespace web
