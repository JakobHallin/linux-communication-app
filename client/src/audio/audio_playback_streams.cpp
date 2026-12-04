#include "audio/audio_playback_streams.h"
#include "audio/audio_stream_mixer.h"

namespace client {
    void AudioPlaybackStreams::expire(Clock::time_point now) {
        for (auto it = streams.begin(); it != streams.end();) {
            if (now - it->second.lastAccepted >= std::chrono::seconds(2)) it = streams.erase(it);
            else ++it;
        }
    }

    bool AudioPlaybackStreams::accept(const media::AudioPacket& packet, Clock::time_point now) {
        expire(now);
        if (!streams.contains(packet.senderId) && streams.size() >= maximumPlaybackStreams) return false;
        auto [it, inserted] = streams.try_emplace(packet.senderId);
        auto& stream = it->second;
        // Opus is stateful: rejected sequences must not advance the decoder.
        if (!stream.jitter.canPush(packet.sequence)) return false;
        const auto decoded = stream.decoder.decode(packet.payload);
        if (!decoded || decoded->size() != media::OpusCodec::frameSamples ||
            !stream.jitter.push(packet.sequence, *decoded)) {
            if (inserted) streams.erase(it);
            return false;
        }
        stream.lastAccepted = now;
        return true;
    }

    std::vector<std::int16_t> AudioPlaybackStreams::mix(Clock::time_point now) {
        expire(now);
        media::AudioStreamMixer mixer;
        for (auto& [sender, stream] : streams) {
            if (const auto frame = stream.jitter.popNext()) mixer.submit(sender, *frame);
        }
        return mixer.mix();
    }
}
