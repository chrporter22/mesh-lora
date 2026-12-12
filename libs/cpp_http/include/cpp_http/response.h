#pragma once

#include "cpp_http/parser.h"

namespace cpp_http {

// Serialize a Response to bytes ready for write(2).
// If response.file_path is set, the body is omitted and the caller is
// expected to sendfile(2) the file instead. In that case the headers still
// include Content-Length with the file's st_size.
std::string serialize(const Response& r);

// Common shortcut: 200 OK with a JSON body.
Response json_ok(std::string body);

// 4xx/5xx shortcut with a JSON error body.
Response json_error(int status, const std::string& reason, const std::string& message);

}  // namespace cpp_http
