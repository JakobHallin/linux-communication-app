#include "audio/audio_playback_streams.h"
#include "../support/check.h"
#include <cmath>
#include <string>

namespace {
std::vector<std::int16_t> tone(double frequency) {
    std::vector<std::int16_t> frame(media::OpusCodec::frameSamples);
    for (std::size_t i = 0; i < frame.size(); ++i)
        frame[i] = static_cast<std::int16_t>(8000 * std::sin(2 * std::acos(-1.0) * frequency * i / 48000));
    return frame;
}
}
int main(int argc, char** argv) {
    using namespace std::chrono_literals;
    const std::string mode = argc > 1 ? argv[1] : "isolation";
    const auto start = client::AudioPlaybackStreams::Clock::time_point{};
    media::OpusCodec aliceEncoder, bobEncoder, aliceReference, bobReference;
    client::AudioPlaybackStreams playback;
    if (mode == "isolation") {
        for (std::uint32_t sequence = 0; sequence < 5; ++sequence) {
            const auto alice = aliceEncoder.encode(tone(440));
            const auto bob = bobEncoder.encode(tone(660));
            const auto expectedAlice = aliceReference.decode(alice);
            const auto expectedBob = bobReference.decode(bob);
            TEST_CHECK(expectedAlice && expectedBob);
            const auto now = start + sequence * 20ms;
            TEST_CHECK(playback.accept({1, 10, sequence, alice}, now));
            TEST_CHECK(playback.accept({1, 20, sequence, bob}, now));
            const auto mixed = playback.mix(now);
            TEST_CHECK(mixed.size() == media::OpusCodec::frameSamples);
            for (std::size_t i = 0; i < mixed.size(); ++i)
                TEST_CHECK(mixed[i] == (static_cast<int>((*expectedAlice)[i]) + (*expectedBob)[i]) / 2);
            // Rejected late duplicates must not advance the stateful decoder.
            TEST_CHECK(!playback.accept({1, 10, sequence, alice}, now));
        }
    } else if (mode == "expiry") {
        const auto bytes = aliceEncoder.encode(tone(440));
        TEST_CHECK(playback.accept({1, 10, 0, bytes}, start));
        const auto silence = playback.mix(start + 2s);
        TEST_CHECK(silence == std::vector<std::int16_t>(media::OpusCodec::frameSamples, 0));
        // A returning sender starts with fresh decoder and sequence state.
        TEST_CHECK(playback.accept({1, 10, 0, bytes}, start + 2s));
        TEST_CHECK(playback.mix(start + 2s) == *aliceReference.decode(bytes));
    } else {
        const auto bytes = aliceEncoder.encode(tone(440));
        for (std::uint32_t sender = 1; sender <= client::maximumPlaybackStreams; ++sender)
            TEST_CHECK(playback.accept({1, sender, 0, bytes}, start));
        TEST_CHECK(!playback.accept({1, 99, 0, bytes}, start));
        // Active streams still progress; inactive ones release their slots.
        TEST_CHECK(playback.accept({1, 1, 1, bytes}, start + 1500ms));
        TEST_CHECK(playback.accept({1, 99, 0, bytes}, start + 2s));
        TEST_CHECK(!playback.accept({1, 99, 1, {}}, start + 3s));
        TEST_CHECK(playback.mix(start + 4s) == std::vector<std::int16_t>(media::OpusCodec::frameSamples, 0));
    }
}
