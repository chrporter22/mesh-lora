#include "web/static_serve.h"

#include <algorithm>

namespace web {

bool static_resolve(const std::filesystem::path& public_dir,
                    const std::string& url_path,
                    std::filesystem::path& out_file,
                    std::string& out_mime) {
    (void)public_dir;
    (void)url_path;
    (void)out_file;
    out_mime = "application/octet-stream";
    return false;
}

}  // namespace web
