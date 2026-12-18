#include "cpp_log/log.h"
#include "cpp_log/redact.h"

#include <atomic>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <iomanip>
#include <mutex>
#include <sstream>

namespace cpp_log {

namespace {

std::atomic<int> g_min_level{static_cast<int>(Level::INFO)};
std::mutex       g_out_mtx;          // serialize writes so lines don't interleave

const char* level_str(Level l) noexcept {
    switch (l) {
        case Level::DEBUG: return "debug";
        case Level::INFO:  return "info";
        case Level::WARN:  return "warn";
        case Level::ERROR: return "error";
    }
    return "info";
}

// JSON-escape a string per RFC 8259 §7.
std::string esc(std::string_view s) {
    std::string out;
    out.reserve(s.size() + 2);
    for (char c : s) {
        switch (c) {
            case '"':  out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b";  break;
            case '\f': out += "\\f";  break;
            case '\n': out += "\\n";  break;
            case '\r': out += "\\r";  break;
            case '\t': out += "\\t";  break;
            default:
                if (static_cast<unsigned char>(c) < 0x20) {
                    char buf[8];
                    std::snprintf(buf, sizeof(buf), "\\u%04x", c);
                    out += buf;
                } else {
                    out += c;
                }
        }
    }
    return out;
}

std::string iso8601_now() {
    using namespace std::chrono;
    auto now = system_clock::now();
    auto secs = time_point_cast<seconds>(now);
    auto us   = duration_cast<microseconds>(now - secs).count();
    std::time_t t = system_clock::to_time_t(secs);
    std::tm tm{};
    gmtime_r(&t, &tm);
    char buf[64];
    std::snprintf(buf, sizeof(buf),
                  "%04d-%02d-%02dT%02d:%02d:%02d.%06luZ",
                  tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday,
                  tm.tm_hour, tm.tm_min, tm.tm_sec,
                  static_cast<unsigned long>(us));
    return buf;
}

}  // namespace

void set_min_level(Level level) noexcept {
    g_min_level.store(static_cast<int>(level));
}

Level min_level() noexcept {
    return static_cast<Level>(g_min_level.load());
}

void log(Level level,
         std::string_view service,
         std::string_view action,
         std::initializer_list<std::pair<std::string_view, std::string>> fields) {
    if (static_cast<int>(level) < g_min_level.load()) return;

    std::ostringstream os;
    os << "{\"ts\":\""     << iso8601_now()                       << "\","
       <<  "\"level\":\""  << level_str(level)                    << "\","
       <<  "\"service\":\""<< esc(redact("service", service))     << "\","
       <<  "\"action\":\"" << esc(redact("action", action))       << "\"";
    for (const auto& [k, v] : fields) {
        os << ",\"" << esc(k) << "\":\"" << esc(redact(k, v)) << "\"";
    }
    os << "}\n";

    std::lock_guard<std::mutex> lk(g_out_mtx);
    std::fputs(os.str().c_str(), stdout);
    std::fflush(stdout);
}

}  // namespace cpp_log
