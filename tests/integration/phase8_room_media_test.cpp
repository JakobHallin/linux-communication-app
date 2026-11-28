#include "../support/tcp_test_support.h"
#include "audio_packet.h"
#include "text_client.h"
#include "video_frame.h"

#include <array>
#include <vector>

namespace {
    class UdpSocket {
    public:
        UdpSocket() : socket_(socket(AF_INET, SOCK_DGRAM, 0)) {
            test::require(socket_.get() >= 0, "Create media socket");
            address_.sin_family = AF_INET;
            address_.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
            test::require(bind(socket_.get(), reinterpret_cast<sockaddr*>(&address_),
                               sizeof(address_)) == 0, "Bind media socket");
            socklen_t length = sizeof(address_);
            test::require(getsockname(socket_.get(), reinterpret_cast<sockaddr*>(&address_),
                                      &length) == 0, "Read media port");
        }
        std::uint16_t port() const { return ntohs(address_.sin_port); }
        void send(std::uint16_t port, const std::vector<std::uint8_t>& bytes) {
            auto destination = address_;
            destination.sin_port = htons(port);
            test::require(!bytes.empty() &&
                sendto(socket_.get(), bytes.data(), bytes.size(), 0,
                       reinterpret_cast<sockaddr*>(&destination), sizeof(destination)) ==
                    static_cast<ssize_t>(bytes.size()), "Send media datagram");
        }
        std::vector<std::uint8_t> receive() {
            pollfd descriptor{socket_.get(), POLLIN, 0};
            test::require(poll(&descriptor, 1, 2000) > 0, "Receive media datagram");
            std::vector<std::uint8_t> bytes(media::maximumVideoDatagramBytes);
            const auto count = recv(socket_.get(), bytes.data(), bytes.size(), 0);
            test::require(count > 0, "Read media datagram");
            bytes.resize(count);
            return bytes;
        }
        void quiet(const std::string& step) {
            pollfd descriptor{socket_.get(), POLLIN, 0};
            test::require(poll(&descriptor, 1, 100) == 0, step);
        }
    private:
        test::ClientSocket socket_;
        sockaddr_in address_{};
    };

    struct Peer {
        Peer(std::uint16_t port, const std::string& name) : control("127.0.0.1", port) {
            test::require(control.connectToServer() && control.sendName(name), "Connect " + name);
            expect("WELCOME " + name);
        }
        void expect(const std::string& line) {
            const auto actual = control.receiveLine(2000);
            test::require(actual == line, "Expected '" + line + "', got '" + actual.value_or("<timeout>") + "'");
        }
        void join(std::uint32_t room, const std::string& name) {
            test::require(control.joinRoom(room), "Request room join");
            expect("ROOM_JOINED " + std::to_string(room) + " " + name);
        }
        void registerMedia(std::uint32_t room) {
            const auto voice = control.registerVoice(audio.port(), 2000);
            test::require(voice.has_value(), "Voice registration in room " + std::to_string(room));
            const auto camera = control.registerVideo(video.port(), 2000);
            test::require(camera.has_value(), "Video registration in room " + std::to_string(room));
            test::require(voice->sessionId == room && camera->sessionId == room &&
                          voice->senderId == camera->senderId, "Media identity follows room membership");
            identity = *voice;
            videoPort = camera->mediaPort;
        }
        media::AudioPacket audioPacket() const {
            return {identity.sessionId, identity.senderId, 7, {1, 2, 3}};
        }
        media::VideoFrame frame(bool screen = false) const {
            return {identity.sessionId, identity.senderId, screen ? 9U : 8U, 320, 240,
                    std::vector<std::uint8_t>(screen ? 80'000 : 100, 0x42)};
        }
        void sendAudio(const media::AudioPacket& packet) {
            audio.send(identity.mediaPort, media::serializeAudioPacket(packet));
        }
        void sendVideo(const media::VideoFrame& frame) {
            for (const auto& bytes : media::serializeVideoFrameDatagrams(frame)) video.send(videoPort, bytes);
        }
        void quiet(const std::string& step) { audio.quiet(step + " (audio)"); video.quiet(step + " (video)"); }
        client::TextClient control;
        UdpSocket audio;
        UdpSocket video;
        client::VoiceReady identity{};
        std::uint16_t videoPort = 0;
    };

    void delivered(Peer& sender, Peer& receiver, bool screen = false) {
        const auto packet = sender.audioPacket();
        sender.sendAudio(packet);
        const auto audio = media::deserializeAudioPacket(receiver.audio.receive());
        test::require(audio && audio->sessionId == packet.sessionId &&
                      audio->senderId == packet.senderId && audio->payload == packet.payload,
                      "Same-room audio delivery");
        const auto expected = sender.frame(screen);
        sender.sendVideo(expected);
        media::VideoFrameReassembler reassembler;
        std::optional<media::VideoFrame> video;
        for (std::size_t index = 0; index < media::serializeVideoFrameDatagrams(expected).size(); ++index) {
            video = reassembler.accept(receiver.video.receive());
        }
        test::require(video && video->sessionId == expected.sessionId &&
                      video->senderId == expected.senderId && video->payload == expected.payload,
                      "Same-room webcam/screen frame delivery");
    }
}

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
