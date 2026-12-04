#include "audio/audio_jitter_buffer.h"
#include "audio/audio_stream_mixer.h"

#include "../support/check.h"
#include <iostream>
#include <string>
#include <vector>

int main(int argc, char** argv) {
    const std::vector<std::int16_t> first(media::OpusCodec::frameSamples, 1000);
    const std::vector<std::int16_t> second(media::OpusCodec::frameSamples, 2000);
    media::AudioJitterBuffer jitter;
    if (argc > 1) {
        const std::string mode = argv[1];
        if (mode == "capacity") {
            for (std::uint32_t i = 0; i < media::AudioJitterBuffer::maximumQueuedFrames; ++i)
                TEST_CHECK(jitter.push(i, first));
            TEST_CHECK(!jitter.push(media::AudioJitterBuffer::maximumQueuedFrames, second));
            TEST_CHECK(jitter.popNext() == first);
            TEST_CHECK(jitter.push(media::AudioJitterBuffer::maximumQueuedFrames, second));
            for (std::size_t i = 1; i < media::AudioJitterBuffer::maximumQueuedFrames; ++i)
                TEST_CHECK(jitter.popNext() == first);
            TEST_CHECK(jitter.popNext() == second);
            TEST_CHECK(!jitter.popNext());
        } else if (mode == "gap") {
            TEST_CHECK(jitter.push(0, first));
            TEST_CHECK(jitter.popNext() == first);
            TEST_CHECK(jitter.push(1'000'000, second));
            TEST_CHECK(jitter.popNext() == second);
            TEST_CHECK(!jitter.push(1, first)); // Old packets stay rejected after resynchronizing.
            TEST_CHECK(jitter.push(1'000'001 + media::AudioJitterBuffer::maximumConcealedGap, first));
            for (std::uint32_t i = 0; i < media::AudioJitterBuffer::maximumConcealedGap; ++i)
                TEST_CHECK(jitter.popNext() == std::vector<std::int16_t>(media::OpusCodec::frameSamples, 0));
            TEST_CHECK(jitter.popNext() == first);
        } else {
            TEST_CHECK(jitter.push(1, first));
            TEST_CHECK(!jitter.push(1, second));
            TEST_CHECK(jitter.popNext() == first);
            TEST_CHECK(!jitter.push(1, second));
            TEST_CHECK(!jitter.popNext());
        }
        return 0;
    }

    TEST_CHECK(jitter.push(2, second));
    TEST_CHECK(jitter.push(1, first));
    TEST_CHECK(jitter.popNext()->front() == 1000);
    TEST_CHECK(jitter.popNext()->front() == 2000);

    TEST_CHECK(jitter.push(4, second));
    const auto concealed = jitter.popNext();
    TEST_CHECK(concealed.has_value());
    TEST_CHECK(concealed->front() == 0);
    TEST_CHECK(jitter.popNext()->front() == 2000);

    media::AudioStreamMixer mixer;
    TEST_CHECK(mixer.submit(1, first));
    TEST_CHECK(mixer.submit(2, second));
    mixer.setMuted(2, true);
    TEST_CHECK(mixer.mix().front() == 1000);
    mixer.setMuted(2, false);
    TEST_CHECK(mixer.mix().front() == 1500);

    std::cout << "Phase 5 audio resilience test passed\n";
}
