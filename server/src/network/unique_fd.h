#pragma once

#include <unistd.h>
#include <utility>

namespace server {
    // Owns one descriptor. shutdown remains an explicit transport operation.
    class UniqueFd {
    public:
        explicit UniqueFd(int value = -1) noexcept : value(value) {}
        ~UniqueFd() { reset(); }
        UniqueFd(const UniqueFd&) = delete;
        UniqueFd& operator=(const UniqueFd&) = delete;
        UniqueFd(UniqueFd&& other) noexcept : value(other.release()) {}
        UniqueFd& operator=(UniqueFd&& other) noexcept {
            if (this != &other) reset(other.release());
            return *this;
        }
        int get() const noexcept { return value; }
        int release() noexcept { return std::exchange(value, -1); }
        void reset(int replacement = -1) noexcept {
            if (value >= 0) ::close(value);
            value = replacement;
        }
    private:
        int value;
    };
}
