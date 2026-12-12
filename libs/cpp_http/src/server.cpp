#include "cpp_http/server.h"

#include <atomic>
#include <thread>

namespace cpp_http {

struct Server::Impl {
    Options              opts;
    std::atomic<bool>    running{false};
};

Server::Server(Options opts) : impl_(new Impl{std::move(opts), {}}) {}
Server::~Server() { delete impl_; }

void Server::stop() noexcept {
    impl_->running.store(false);
}

void Server::run() {
    impl_->running.store(true);

    // Stub loop. Real implementation:
    //   1. open listening socket on opts.bind_addr:opts.port
    //   2. io_uring ring setup, register the listen fd
    //   3. loop:
    //        - submit SQE for accept on listen fd
    //        - on accept CQE: register the new fd, submit recv SQE
    //        - on recv CQE: feed bytes to Parser; if complete, build
    //          Response via opts.handler, submit sendfile/write SQEs
    //        - on send CQE: submit close or re-arm recv
    //   4. loop checks impl_->running each iteration; on stop() returns.
    while (impl_->running.load()) {
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
}

}  // namespace cpp_http
