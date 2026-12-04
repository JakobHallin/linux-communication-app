#pragma once

#include "audio/audio_codec.h"
#include "audio/audio_jitter_buffer.h"
#include <chrono>
#include <unordered_map>

namespace client {
    constexpr std::size_t maximumPlaybackStreams = 16;

    // Owned by the playback thread. Explicit times must be nondecreasing.
    class AudioPlaybackStreams {
    public:
        using Clock = std::chrono::steady_clock;
        bool accept(const media::AudioPacket& packet, Clock::time_point now = Clock::now());
        std::vector<std::int16_t> mix(Clock::time_point now = Clock::now());
    private:
        struct Stream {
            media::OpusCodec decoder;
            media::AudioJitterBuffer jitter;
            Clock::time_point lastAccepted;
        };
        void expire(Clock::time_point now);
        std::unordered_map<std::uint32_t, Stream> streams;
    };
}
