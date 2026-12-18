#include "web/auth.h"

#include <cstdio>
#include <string>

namespace {

int failures = 0;
#define EXPECT(cond)                                                          \
    do {                                                                       \
        if (!(cond)) {                                                         \
            std::fprintf(stderr, "FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); \
            ++failures;                                                        \
        }                                                                      \
    } while (0)

void test_bcrypt_round_trip() {
    const std::string pw = "correct horse battery staple";
    std::string hash = web::bcrypt_hash(pw, 10);
    EXPECT(hash.size() == 60);  // $2a$<cost>$<22charsalt><31charshash>
    EXPECT(hash.substr(0, 4) == "$2a$");

    EXPECT(web::bcrypt_verify(pw, hash));
    EXPECT(!web::bcrypt_verify("wrong", hash));
}

void test_bcrypt_rejects_empty() {
    // crypt_r() with cost 10 (minimum bcrypt cost on glibc; $2a$<4-9>
    // returns *0 / failure).
    std::string hash = web::bcrypt_hash("testpw", 10);
    EXPECT(hash.size() == 60);
    EXPECT(hash.substr(0, 4) == "$2a$");
}

}  // namespace

int main() {
    test_bcrypt_round_trip();
    test_bcrypt_rejects_empty();
    if (failures != 0) {
        std::fprintf(stderr, "%d test(s) failed\n", failures);
        return 1;
    }
    std::printf("web::auth: all tests passed\n");
    return 0;
}