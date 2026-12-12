#pragma once

#include <filesystem>
#include <string>

namespace web {

// Resolve a request path under public_dir and return the absolute file path.
// Returns false if the path would escape public_dir (e.g. `../etc/passwd`).
//
// This is a stub. Real implementation:
//   1. URL-decode the path.
//   2. Reject any segment starting with `.` or containing `..`.
//   3. Default `/` to `/index.html`.
//   4. Open the file, stat it, return its size and fd for sendfile().
bool static_resolve(const std::filesystem::path& public_dir,
                    const std::string& url_path,
                    std::filesystem::path& out_file,
                    std::string& out_mime);

}  // namespace web
