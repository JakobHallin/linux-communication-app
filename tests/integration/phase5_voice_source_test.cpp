#include "../support/tcp_test_support.h"
#include "audio/voice_packet_receiver.h"

namespace {
struct Endpoint {
    test::ClientSocket socket{::socket(AF_INET, SOCK_DGRAM, 0)};
    sockaddr_in address{};
    Endpoint(const char* ip = "127.0.0.1", std::uint16_t port = 0) {
        test::require(socket.get() >= 0, "Create UDP endpoint");
        address.sin_family = AF_INET;
        address.sin_port = htons(port);
        test::require(inet_pton(AF_INET, ip, &address.sin_addr) == 1, "Parse endpoint address");
        test::require(bind(socket.get(), reinterpret_cast<sockaddr*>(&address), sizeof(address)) == 0,
                      "Bind UDP endpoint");
        socklen_t length = sizeof(address);
        test::require(getsockname(socket.get(), reinterpret_cast<sockaddr*>(&address), &length) == 0,
                      "Read UDP endpoint");
    }
    void send(Endpoint& receiver, const std::vector<std::uint8_t>& bytes) {
        test::require(sendto(socket.get(), bytes.data(), bytes.size(), 0,
            reinterpret_cast<sockaddr*>(&receiver.address), sizeof(receiver.address)) ==
            static_cast<ssize_t>(bytes.size()), "Send test datagram");
        pollfd ready{receiver.socket.get(), POLLIN, 0};
        test::require(poll(&ready, 1, 1000) > 0, "Datagram ready to receive");
    }
};
}
int main(int argc, char** argv) {
    return test::run("Voice relay source boundary", [&] {
        const std::string mode = argc > 1 ? argv[1] : "port";
        Endpoint relay, receiver;
        const media::AudioPacket valid{1, 2, 0, std::vector<std::uint8_t>(1180, 0x55)};
        const auto bytes = media::serializeAudioPacket(valid);
        test::require(bytes.size() == media::maximumAudioPacketBytes, "Maximum-size packet fixture");
        const auto receive = [&] {
            return client::receiveVoicePacket(receiver.socket.get(), relay.address, 1, 1);
        };
        test::require(!receive(), "Empty socket returns immediately");
        if (mode == "port" || mode == "address") {
            Endpoint impostor(mode == "address" ? "127.0.0.2" : "127.0.0.1",
                              mode == "address" ? ntohs(relay.address.sin_port) : 0);
            impostor.send(receiver, bytes);
            test::require(!receive(), "Reject valid audio from wrong relay " + mode);
        } else if (mode == "oversized") {
            auto oversized = bytes;
            oversized.push_back(0x99);
            relay.send(receiver, oversized);
            test::require(!receive(), "Reject truncated prefix of oversized datagram");
        } else {
            relay.send(receiver, media::serializeAudioPacket({2, 2, 0, {1}}));
            test::require(!receive(), "Reject different session");
            relay.send(receiver, media::serializeAudioPacket({1, 1, 0, {1}}));
            test::require(!receive(), "Reject own sender identity");
            relay.send(receiver, {1, 2, 3});
            test::require(!receive(), "Reject malformed audio");
        }
        relay.send(receiver, bytes);
        const auto accepted = receive();
        test::require(accepted && accepted->sessionId == 1 && accepted->senderId == 2 &&
                      accepted->payload == valid.payload, "Valid relay audio survives rejected traffic");
        test::require(!receive(), "Receive consumes one complete datagram");
    });
}
