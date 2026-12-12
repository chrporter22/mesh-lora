#pragma once

#include <cstdint>
#include <string>
#include <filesystem>

namespace web {

inline constexpr const char *kServiceName = "web";

inline constexpr uint16_t kDefaultPort = 8080;

// Default location of the static Vite build output. In the Docker image this
// is mounted read-only into the container; in dev, `npm run dev` in
// apps/web-frontend/ runs the Vite dev server on a separate port.
inline constexpr const char *kDefaultPublicDir = "public";

struct Config {
    uint16_t                 port      = kDefaultPort;
    std::filesystem::path    public_dir = kDefaultPublicDir;
};

}  // namespace web
