#include "web/static_serve.h"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <random>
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

class TempDir {
public:
    TempDir() {
        path_ = std::filesystem::temp_directory_path() /
                ("mesh-lora-test-" + std::to_string(std::random_device{}()));
        std::filesystem::create_directories(path_);
    }
    ~TempDir() {
        std::error_code ec;
        std::filesystem::remove_all(path_, ec);
    }
    const std::filesystem::path& path() const { return path_; }

private:
    std::filesystem::path path_;
};

void touch(const std::filesystem::path& p, const std::string& content = "") {
    std::ofstream f(p);
    f << content;
}

void test_default_index_html() {
    TempDir tmp;
    touch(tmp.path() / "index.html", "<html>hi</html>");

    std::filesystem::path out;
    std::string           mime;
    EXPECT(web::static_resolve(tmp.path(), "/", out, mime));
    EXPECT(out.filename() == "index.html");
    EXPECT(mime.find("text/html") != std::string::npos);
}

void test_assets_path() {
    TempDir tmp;
    std::filesystem::create_directories(tmp.path() / "assets");
    touch(tmp.path() / "assets" / "main.js", "console.log(1);");

    std::filesystem::path out;
    std::string           mime;
    EXPECT(web::static_resolve(tmp.path(), "/assets/main.js", out, mime));
    EXPECT(out.filename() == "main.js");
    EXPECT(mime.find("javascript") != std::string::npos);
}

void test_url_decode() {
    std::string s = "hello%20world%2Fpath";
    EXPECT(web::url_decode(s));
    EXPECT(s == "hello world/path");
}

void test_url_decode_bad() {
    std::string s = "bad%2";
    EXPECT(!web::url_decode(s));

    std::string s2 = "bad%zz";
    EXPECT(!web::url_decode(s2));
}

void test_path_traversal_rejected() {
    TempDir tmp;
    // File outside public_dir
    touch(tmp.path() / ".." / "secret.txt", "secret");  // likely fails, that's ok

    std::filesystem::path out;
    std::string           mime;
    EXPECT(!web::static_resolve(tmp.path(), "/../etc/passwd", out, mime));
    EXPECT(!web::static_resolve(tmp.path(), "/..", out, mime));
    EXPECT(!web::static_resolve(tmp.path(), "/foo/../bar", out, mime));
}

void test_dot_segment_rejected() {
    TempDir tmp;
    touch(tmp.path() / ".env", "secret");

    std::filesystem::path out;
    std::string           mime;
    EXPECT(!web::static_resolve(tmp.path(), "/.env", out, mime));
}

void test_missing_file_rejected() {
    TempDir tmp;

    std::filesystem::path out;
    std::string           mime;
    EXPECT(!web::static_resolve(tmp.path(), "/missing.html", out, mime));
}

void test_mime_types() {
    EXPECT(web::mime_for("foo.html").find("text/html") != std::string::npos);
    EXPECT(web::mime_for("foo.css").find("text/css") != std::string::npos);
    EXPECT(web::mime_for("foo.svg").find("svg") != std::string::npos);
    EXPECT(web::mime_for("foo.png").find("png") != std::string::npos);
    EXPECT(web::mime_for("foo.ico").find("icon") != std::string::npos);
    EXPECT(web::mime_for("foo.woff2").find("woff") != std::string::npos);
    EXPECT(web::mime_for("foo.unknown") == "application/octet-stream");
}

}  // namespace

int main() {
    test_default_index_html();
    test_assets_path();
    test_url_decode();
    test_url_decode_bad();
    test_path_traversal_rejected();
    test_dot_segment_rejected();
    test_missing_file_rejected();
    test_mime_types();
    if (failures != 0) {
        std::fprintf(stderr, "%d test(s) failed\n", failures);
        return 1;
    }
    std::printf("web::static_serve: all tests passed\n");
    return 0;
}