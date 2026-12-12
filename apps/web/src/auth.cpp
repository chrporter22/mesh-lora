#include "web/auth.h"

namespace web {

bool handle_login(const std::string& request_body, std::string& response_body) {
    (void)request_body;
    response_body = R"({"error":"not_implemented"})";
    return false;
}

}  // namespace web
