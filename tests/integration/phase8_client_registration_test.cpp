#include "../support/client_listener.h"

int main(int argc, char** argv) {
    return test::run("Phase 8 client media registration", [&] {
        test::Listener listener;
        client::TextClient client("127.0.0.1", listener.port);
        test::require(client.connectToServer(), "Connect");
        test::ClientSocket peer(listener.acceptClient());
        const std::string mode = argc > 1 ? argv[1] : "interleaved";
        if (mode == "invalid") {
            for (const bool video : {false, true}) {
                const std::string prefix = video ? "VIDEO_READY " : "VOICE_READY ";
                for (const auto* fields : {"0 1 12345", "1 0 12345", "-1 1 12345", "1 -1 12345",
                        "+1 1 12345", "4294967296 1 12345", "1 4294967296 12345", "1 1 0",
                        "1 1 65536", "1 1 -1", "1 1 12345 extra", "1 1", "1x 1 12345"}) {
                    test::require(test::sendAll(peer.get(), prefix + fields + "\n"), "Send invalid reply");
                    const bool accepted = video ? client.registerVideo(12345, 1000).has_value()
                                                : client.registerVoice(12345, 1000).has_value();
                    test::require(!accepted, "Reject malformed reply: " + prefix + fields);
                    test::expectLine(peer.get(), video ? "VIDEO_PORT 12345" : "VOICE_PORT 12345", "Registration request");
                }
                test::require(test::sendAll(peer.get(), prefix + "4294967295 4294967295 65535\n"), "Send boundary reply");
                if (video) {
                    const auto ready = client.registerVideo(12345, 1000);
                    test::require(ready && ready->sessionId == UINT32_MAX && ready->senderId == UINT32_MAX &&
                                  ready->mediaPort == UINT16_MAX, "Accept valid video boundaries");
                } else {
                    const auto ready = client.registerVoice(12345, 1000);
                    test::require(ready && ready->sessionId == UINT32_MAX && ready->senderId == UINT32_MAX &&
                                  ready->mediaPort == UINT16_MAX, "Accept valid voice boundaries");
                }
                test::expectLine(peer.get(), video ? "VIDEO_PORT 12345" : "VOICE_PORT 12345", "Boundary request");
            }
            return;
        }
        if (mode == "deadline") {
            std::jthread chatter([&](std::stop_token stop) {
                for (int n = 0; n < 50 && !stop.stop_requested(); ++n) {
                    if (!test::sendAll(peer.get(), "FROM Bob waiting\n")) return;
                    std::this_thread::sleep_for(std::chrono::milliseconds(10));
                }
            });
            const auto start = test::Clock::now();
            test::require(!client.registerVoice(12345, 50), "Registration times out without READY");
            const auto elapsed = test::Clock::now() - start;
            chatter.request_stop();
            test::require(elapsed >= std::chrono::milliseconds(30) && elapsed < std::chrono::milliseconds(250),
                          "One registration deadline across unrelated frames");
            test::require(client.receiveLine(0) == "FROM Bob waiting", "Timed-out registration preserves chat");
            return;
        }
        test::require(test::sendAll(peer.get(),
            "FROM Bob first\nROOM_EVENT 2 JOINED 7 Carol\nVOICE_READY 2 1 12345\n"), "Send interleaved voice reply");
        const auto voice = client.registerVoice(12345, 1000);
        test::require(voice && voice->sessionId == 2 && voice->senderId == 1 && voice->mediaPort == 12345,
                      "Voice registration survives interleaved chat/events");
        test::expectLine(peer.get(), "VOICE_PORT 12345", "Voice request");
        // Deferred frames must not block a subsequent registration.
        test::require(test::sendAll(peer.get(), "FROM Bob second\nVIDEO_READY 2 1 23456\nFROM Bob third\n"), "Send video reply");
        const auto video = client.registerVideo(23456, 1000);
        test::require(video && video->sessionId == 2 && video->mediaPort == 23456, "Video registration with queued events");
        test::expectLine(peer.get(), "VIDEO_PORT 23456", "Video request");
        test::require(!client.receiveLine(-1), "Negative timeout leaves deferred frames untouched");
        for (const auto* line : {"FROM Bob first", "ROOM_EVENT 2 JOINED 7 Carol", "FROM Bob second", "FROM Bob third"})
            test::require(client.receiveLine(1000) == line, "Preserve asynchronous frame order");
        test::require(test::sendAll(peer.get(), "FROM Bob retained\nROOM_ERROR MEDIA_UNAVAILABLE\n"), "Send registration error");
        test::require(!client.registerVoice(12345, 1000), "Server error fails registration");
        test::expectLine(peer.get(), "VOICE_PORT 12345", "Failed registration request");
        test::require(client.receiveLine(0) == "FROM Bob retained", "Server error preserves earlier chat");
        test::require(test::sendAll(peer.get(), "FROM Bob stale\nVOICE_READY 1 1 12345\n"), "Defer old-connection chat");
        test::require(client.registerVoice(12345, 1000).has_value(), "Register before reconnect");
        client.close();
        test::require(client.connectToServer(), "Reconnect");
        test::ClientSocket replacement(listener.acceptClient());
        test::require(test::sendAll(replacement.get(), "WELCOME Alice\n"), "Welcome after reconnect");
        test::require(client.receiveLine(1000) == "WELCOME Alice", "Reconnect clears deferred frames");
    });
}
