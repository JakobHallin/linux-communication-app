#include "../support/tcp_test_support.h"
#include <liburing.h>

namespace {
    std::atomic<int> interruptedWaits{0};
}

extern "C" int __real_io_uring_wait_cqe_timeout(io_uring*, io_uring_cqe**, __kernel_timespec*);
extern "C" int __wrap_io_uring_wait_cqe_timeout(
    io_uring* ring, io_uring_cqe** completion, __kernel_timespec* timeout) {
    if (interruptedWaits.load() > 0) {
        --interruptedWaits;
        return -EINTR;
    }
    return __real_io_uring_wait_cqe_timeout(ring, completion, timeout);
}

int main(int argc, char**) {
    // Inject interruption at the real wait boundary without timing-dependent signals.
    if (argc > 1) interruptedWaits = 2;
    return test::run("Phase 2 asynchronous round trip", [] {
        test::RunningServer fixture;
        test::require(test::waitFor([&] { return fixture.server.port() != 0; }),
                      "io_uring server did not start");
        const test::ClientSocket client(test::connectClient(fixture.server.port()));
        test::require(client.get() >= 0, "Client could not connect");

        // Use today's line protocol rather than the obsolete raw-echo protocol.
        // Separate writes exercise the stream parser without assuming TCP
        // preserves write boundaries or guarantees separate receive completions.
        test::require(test::sendAll(client.get(), "NAME io_"),
                      "Could not send the first handshake fragment");
        test::require(test::sendAll(client.get(), "uring\n"),
                      "Could not send the final handshake fragment");
        test::expectLine(client.get(), "WELCOME io_uring", "Asynchronous response");
        test::require(interruptedWaits == 0, "Both interrupted waits were retried");
    });
}
