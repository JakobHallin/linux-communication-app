#include "../support/tcp_test_support.h"
#include "../support/check.h"
#include <liburing.h>

#include <atomic>
#include <cerrno>
#include <string>

namespace {
    std::atomic<int> failOpcode{-1};
    std::atomic<bool> failed{false};
}

extern "C" int __real_io_uring_submit(io_uring*);
extern "C" int __wrap_io_uring_submit(io_uring* ring) {
    const auto& sq = ring->sq;
    const auto& entry = sq.sqes[(sq.sqe_tail - 1) & *sq.kring_mask];
    if (entry.opcode == failOpcode.load() && !failed.exchange(true)) return -EIO;
    return __real_io_uring_submit(ring);
}

int main(int argc, char** argv) {
    const std::string scenario = argc > 1 ? argv[1] : "idle";
    if (scenario == "accept") {
        failOpcode = IORING_OP_ACCEPT;
        server::TcpServer server(0);
        TEST_CHECK(server.start() == -1);
        TEST_CHECK(failed);
        TEST_CHECK(server.activeConnectionCount() == 0);
        TEST_CHECK(server.mediaPort() == 0 && server.videoMediaPort() == 0);
        return 0;
    }
    return test::run("TCP pending I/O lifetime: " + scenario, [&] {
        test::RunningServer fixture;
        test::require(test::waitFor([&] { return fixture.server.port() != 0; }), "Server startup");
        if (scenario == "receive") failOpcode = IORING_OP_RECV;
        if (scenario == "send") failOpcode = IORING_OP_SEND;
        test::ClientSocket peer(test::connectClient(fixture.server.port()));
        test::require(peer.get() >= 0, "Connect peer");
        if (scenario == "send") test::require(test::sendAll(peer.get(), "NAME Alice\n"), "Send identity");
        if (scenario == "receive" || scenario == "send") {
            test::require(test::waitFor([&] { return failed.load(); }), "Injected submit failure observed");
            test::require(test::waitFor([&] { return fixture.server.activeConnectionCount() == 0; }),
                          "Failed operation and connection cleaned up");
        } else {
            test::require(test::waitFor([&] { return fixture.server.activeConnectionCount() == 1; }),
                          "Idle receive is pending at shutdown");
            // Keep the peer open while shutting down: the server must release
            // its own pending accept/receive operations without peer cooperation.
            fixture.server.closeServer();
            test::require(test::waitFor([&] { return fixture.server.activeConnectionCount() == 0; }),
                          "Shutdown drained idle I/O");
        }
    });
}
