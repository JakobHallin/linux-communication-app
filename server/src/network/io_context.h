#pragma once

#include <liburing.h>

namespace server {
    // The transport must retain operation metadata and buffers until reset().
    // Ring teardown is explicit; this owner does not free pending operations.
    class IoContext {
    public:
        IoContext() = default;
        ~IoContext() { reset(); }
        IoContext(const IoContext&) = delete;
        IoContext& operator=(const IoContext&) = delete;
        int initialize() {
            const int result = io_uring_queue_init(64, &ring, 0);
            initialized = result >= 0;
            return result;
        }
        io_uring* get() { return initialized ? &ring : nullptr; }
        void reset() {
            if (initialized) io_uring_queue_exit(&ring);
            initialized = false;
        }
    private:
        io_uring ring{};
        bool initialized = false;
    };
}
