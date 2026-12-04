#pragma once
#include "tcp_test_support.h"
#include "audio/audio_packet.h"
#include "network/text_client.h"
#include "video/video_frame.h"

#include <array>
#include <vector>

namespace test::rooms {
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
