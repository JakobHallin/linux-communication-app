#include "../support/room_media_test_support.h"

using namespace test::rooms;

int main() {
    return test::run("Phase 8 media room isolation", [] {
        test::RunningServer fixture;
        test::require(test::waitFor([&] { return fixture.server.port() != 0; }), "Server startup");
        Peer alice(fixture.server.port(), "Alice");
        Peer bob(fixture.server.port(), "Bob");
        Peer carol(fixture.server.port(), "Carol");
        Peer dave(fixture.server.port(), "Dave");
        test::require(alice.control.createRoom("gaming"), "Create gaming room");
        alice.expect("ROOM_CREATED 2 gaming");
        alice.join(2, "gaming");
        bob.join(2, "gaming");
        alice.registerMedia(2);
        bob.registerMedia(2);
        carol.registerMedia(1);
        dave.registerMedia(1);

        // Real UDP delivery in both rooms, including fragmented screen-sized frames.
        for (const bool screen : {false, true}) {
            delivered(alice, bob, screen);
            alice.quiet("No sender echo");
            carol.quiet("Gaming must not leak into general");
            dave.quiet("Gaming must not leak into general");
            delivered(carol, dave, screen);
            alice.quiet("General must not leak into gaming");
            bob.quiet("General must not leak into gaming");
        }

        // Changing the packet's room or claiming a known member's identity must
        // not grant access to another room. Reject each fragment before assembly.
        auto wrongRoomAudio = alice.audioPacket();
        wrongRoomAudio.sessionId = 1;
        auto wrongRoomVideo = alice.frame();
        wrongRoomVideo.sessionId = 1;
        alice.sendAudio(wrongRoomAudio);
        alice.sendVideo(wrongRoomVideo);
        alice.sendAudio(carol.audioPacket());
        alice.sendVideo(carol.frame());
        for (auto* peer : {&bob, &carol, &dave}) peer->quiet("Reject cross-room identity claims");

        auto screen = carol.frame(true);
        screen.sequence = 100;
        auto forgedScreen = screen;
        forgedScreen.payload.assign(screen.payload.size(), 0x99);
        const auto forgedParts = media::serializeVideoFrameDatagrams(forgedScreen);
        const auto genuineParts = media::serializeVideoFrameDatagrams(screen);
        alice.video.send(alice.videoPort, forgedParts.front());
        carol.video.send(carol.videoPort, genuineParts.back());
        dave.video.quiet("Foreign fragment must not complete a member's frame");
        carol.video.send(carol.videoPort, genuineParts.front());
        media::VideoFrameReassembler assembler;
        std::optional<media::VideoFrame> assembled;
        for (std::size_t i = 0; i < genuineParts.size(); ++i) assembled = assembler.accept(dave.video.receive());
        test::require(assembled && assembled->payload == screen.payload, "Foreign fragment did not poison assembly");

        alice.join(2, "gaming");
        test::require(alice.control.joinRoom(999), "Invalid switch");
        alice.expect("ROOM_ERROR NOT_FOUND");
        // Switching revokes both registrations before acknowledgement. The client
        // explicitly registers fresh endpoints/identity in the destination.
        const auto previousAudio = alice.audioPacket();
        const auto previousVideo = alice.frame(true);
        alice.join(1, "general");
        alice.sendAudio(previousAudio);
        alice.sendVideo(previousVideo);
        bob.quiet("Switch revokes old-room sending");
        bob.sendAudio(bob.audioPacket());
        bob.sendVideo(bob.frame());
        alice.quiet("Switch revokes old-room receiving");
        alice.registerMedia(1);
        alice.sendAudio(previousAudio);
        alice.sendVideo(previousVideo);
        bob.quiet("Re-registration must not restore old-room access");
        delivered(alice, carol);
        // Dave receives the same general-room traffic.
        dave.audio.receive();
        dave.video.receive();
        test::require(alice.control.leaveRoom(), "Active media leave");
        alice.expect("ROOM_LEFT");
        alice.sendAudio(alice.audioPacket());
        alice.sendVideo(alice.frame());
        carol.quiet("Leave revokes audio and video");
        dave.quiet("Leave revokes audio and video");
        alice.join(2, "gaming");
        alice.registerMedia(2);
        delivered(alice, bob);

        // Disconnect revokes both sending and receiving while UDP sockets remain open.
        alice.control.close();
        test::require(test::waitFor([&] { return fixture.server.activeConnectionCount() == 3; }), "Disconnect cleanup");
        alice.sendAudio(alice.audioPacket());
        alice.sendVideo(alice.frame(true));
        bob.quiet("Disconnected sender is revoked");
        bob.sendAudio(bob.audioPacket());
        bob.sendVideo(bob.frame());
        alice.quiet("Disconnected receiver is removed");

        test::require(alice.control.connectToServer() && alice.control.sendName("Alice"), "Reconnect");
        alice.expect("WELCOME Alice");
        const auto oldIdentity = alice.identity;
        alice.registerMedia(1);
        test::require(alice.identity.senderId != oldIdentity.senderId, "Reconnect gets a fresh identity");
        alice.sendAudio({oldIdentity.sessionId, oldIdentity.senderId, 99, {4}});
        bob.quiet("Old identity remains revoked after reconnect");
        carol.control.close();
        test::require(test::waitFor([&] { return fixture.server.activeConnectionCount() == 3; }), "Second disconnect cleanup");
        delivered(alice, dave);
        bob.quiet("Reconnected client starts in general");

        Peer outsider(fixture.server.port(), "Outsider");
        test::require(outsider.control.leaveRoom(), "Leave before registering media");
        outsider.expect("ROOM_LEFT");
        test::require(outsider.control.sendVoicePort(outsider.audio.port()), "Request voice without membership");
        outsider.expect("ROOM_ERROR MEDIA_UNAVAILABLE");
        test::require(outsider.control.sendVideoPort(outsider.video.port()), "Request video without membership");
        outsider.expect("ROOM_ERROR MEDIA_UNAVAILABLE");
    });
}
