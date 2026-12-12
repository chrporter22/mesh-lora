#pragma once

#include <initializer_list>
#include <string>
#include <string_view>
#include <utility>

namespace cpp_log {

enum class Level { DEBUG, INFO, WARN, ERROR };

void log(Level level,
         std::string_view service,
         std::string_view action,
         std::initializer_list<std::pair<std::string_view, std::string>> fields);

inline void debug(std::string_view s, std::string_view a,
                  std::initializer_list<std::pair<std::string_view, std::string>> f = {}) {
    log(Level::DEBUG, s, a, f);
}
inline void info(std::string_view s, std::string_view a,
                 std::initializer_list<std::pair<std::string_view, std::string>> f = {}) {
    log(Level::INFO, s, a, f);
}
inline void warn(std::string_view s, std::string_view a,
                 std::initializer_list<std::pair<std::string_view, std::string>> f = {}) {
    log(Level::WARN, s, a, f);
}
inline void error(std::string_view s, std::string_view a,
                  std::initializer_list<std::pair<std::string_view, std::string>> f = {}) {
    log(Level::ERROR, s, a, f);
}

// Configure the minimum emitted level. Default is INFO.
void set_min_level(Level level) noexcept;
Level min_level() noexcept;

}  // namespace cpp_log
