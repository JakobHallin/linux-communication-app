#include "video/video_frame.h"

#include "../support/check.h"
#include <cstdint>
#include <iostream>
#include <string>
#include <utility>
#include <vector>

namespace {
auto fragments(std::uint32_t sender, std::uint32_t sequence) {
    return media::serializeVideoFrameDatagrams({11, sender, sequence, 320, 240,
                                               std::vector<std::uint8_t>(80'000, 0x5a)});
}
void checkLimit(bool global) {
    media::VideoFrameReassembler reassembler;
    const auto limit = global ? media::maximumPendingVideoFrames :
                               media::maximumPendingVideoFramesPerSender;
    for (std::size_t i = 0; i < limit; ++i) {
        const auto parts = fragments(global ? 1 + i / media::maximumPendingVideoFramesPerSender : 1, i);
        TEST_CHECK(!reassembler.accept(parts.front()));
    }
    const auto overflow = fragments(global ? 99 : 1, 100);
    TEST_CHECK(!reassembler.accept(overflow.front()));
    TEST_CHECK(!reassembler.accept(overflow.back())); // Full quota rejects new frames.
    if (!global) {
        const auto other = fragments(2, 0);
        TEST_CHECK(!reassembler.accept(other.front()));
        TEST_CHECK(reassembler.accept(other.back())); // One sender cannot fill everyone's quota.
    }
    const auto first = fragments(1, 0);
    const auto completed = reassembler.accept(first.back());
    TEST_CHECK(completed && completed->payload.size() == 80'000);
    TEST_CHECK(!reassembler.accept(overflow.front()));
    TEST_CHECK(reassembler.accept(overflow.back())); // Completion frees capacity.
    reassembler.discardSender(11, 1);
    const auto retry = fragments(1, 101);
    TEST_CHECK(!reassembler.accept(retry.front()));
    TEST_CHECK(reassembler.accept(retry.back())); // Revocation frees capacity too.
}
void checkMalformed(const std::string& mode) {
    media::VideoFrameReassembler reassembler;
    const auto parts = fragments(1, 0);
    auto invalid = parts.front();
    if (mode == "count") { invalid[24] = 0xff; invalid[25] = 0xff; }
    else invalid.pop_back();
    TEST_CHECK(!reassembler.accept(invalid));
    TEST_CHECK(!reassembler.accept(parts.front()));
    const auto result = reassembler.accept(parts.back());
    TEST_CHECK(result && result->payload == std::vector<std::uint8_t>(80'000, 0x5a));
}
void checkExpiry(const std::string& mode) {
    using namespace std::chrono_literals;
    const auto start = std::chrono::steady_clock::time_point{};
    media::VideoFrameReassembler reassembler;
    if (mode == "expiry_quota") {
        for (std::size_t i = 0; i < media::maximumPendingVideoFrames; ++i) {
            const auto parts = fragments(1 + i / media::maximumPendingVideoFramesPerSender, i);
            TEST_CHECK(!reassembler.accept(parts.front(), start));
        }
        for (std::size_t i = 0; i < media::maximumPendingVideoFrames; ++i) {
            const auto parts = fragments(1 + i / media::maximumPendingVideoFramesPerSender, i);
            TEST_CHECK(!reassembler.accept(parts.front(), start + 1500ms));
        }
        const auto fresh = fragments(1, 100);
        TEST_CHECK(!reassembler.accept(fresh.front(), start + 2s));
        TEST_CHECK(reassembler.accept(fresh.back(), start + 2s));
        return;
    }
    const auto parts = mode == "expiry_duplicate" ? fragments(1, 0) :
        media::serializeVideoFrameDatagrams({11, 1, 0, 320, 240,
                                             std::vector<std::uint8_t>(200'000, 0x5a)});
    TEST_CHECK(!reassembler.accept(parts.front(), start));
    if (mode == "expiry_duplicate")
        TEST_CHECK(!reassembler.accept(parts.front(), start + 1500ms));
    else
        for (std::size_t i = 1; i + 1 < parts.size(); ++i)
            TEST_CHECK(!reassembler.accept(parts[i], start + 1500ms));
    TEST_CHECK(!reassembler.accept(parts.back(), start + 2s));

    // Completing just before the deadline still works, including duplicates.
    media::VideoFrameReassembler onTime;
    TEST_CHECK(!onTime.accept(parts.front(), start));
    TEST_CHECK(!onTime.accept(parts.front(), start + 1500ms));
    std::optional<media::VideoFrame> result;
    for (std::size_t i = 1; i < parts.size(); ++i)
        result = onTime.accept(parts[i], start + 1999ms);
    TEST_CHECK(result && result->payload.size() == (mode == "expiry_duplicate" ? 80'000 : 200'000));
}
}

int main(int argc, char** argv) {
    if (argc > 1) {
        const std::string mode = argv[1];
        if (mode == "global" || mode == "sender") checkLimit(mode == "global");
        else if (mode.starts_with("expiry_")) checkExpiry(mode);
        else checkMalformed(mode);
        return 0;
    }
    media::VideoFrame original{
        .sessionId = 11,
        .senderId = 4,
        .sequence = 91,
        .width = 1920,
        .height = 1080,
        .payload = std::vector<std::uint8_t>(200'000, 0x5a)
    };

    const auto datagrams = media::serializeVideoFrameDatagrams(original);
    TEST_CHECK(datagrams.size() > 1);
    for (const auto& datagram : datagrams) {
        TEST_CHECK(datagram.size() <= media::maximumVideoDatagramBytes);
    }

    media::VideoFrameReassembler reassembler;
    std::optional<media::VideoFrame> rebuilt;
    for (auto it = datagrams.rbegin(); it != datagrams.rend(); ++it) {
        rebuilt = reassembler.accept(*it);
    }
    TEST_CHECK(rebuilt.has_value());
    TEST_CHECK(rebuilt->sessionId == original.sessionId);
    TEST_CHECK(rebuilt->senderId == original.senderId);
    TEST_CHECK(rebuilt->sequence == original.sequence);
    TEST_CHECK(rebuilt->width == original.width);
    TEST_CHECK(rebuilt->height == original.height);
    TEST_CHECK(rebuilt->payload == original.payload);

    original.payload.assign(media::maximumVideoFrameBytes, 0x7b);
    const auto maximum = media::serializeVideoFrameDatagrams(original);
    for (auto it = maximum.rbegin(); it != maximum.rend(); ++it) {
        rebuilt = reassembler.accept(*it);
    }
    TEST_CHECK(rebuilt && rebuilt->payload == original.payload);

    std::cout << "Phase 7 video fragmentation test passed\n";
}
