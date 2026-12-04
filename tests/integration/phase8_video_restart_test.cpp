#include "../support/tcp_test_support.h"
#include "network/video_udp_transport.h"

namespace {
    struct Sender {
        test::ClientSocket socket{::socket(AF_INET, SOCK_DGRAM, 0)};
        sockaddr_in endpoint{};
        Sender() {
            test::require(socket.get() >= 0, "Create UDP sender");
            endpoint.sin_family = AF_INET;
            endpoint.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
            test::require(bind(socket.get(), reinterpret_cast<sockaddr*>(&endpoint), sizeof(endpoint)) == 0,
                          "Bind sender");
            socklen_t length = sizeof(endpoint);
            test::require(getsockname(socket.get(), reinterpret_cast<sockaddr*>(&endpoint), &length) == 0,
                          "Read sender endpoint");
        }
        void send(std::uint16_t port, const std::vector<std::uint8_t>& bytes) {
            auto destination = endpoint;
            destination.sin_port = htons(port);
            test::require(sendto(socket.get(), bytes.data(), bytes.size(), 0,
                                reinterpret_cast<sockaddr*>(&destination), sizeof(destination)) ==
                          static_cast<ssize_t>(bytes.size()), "Send fragment");
        }
    };
}

int main(int argc, char** argv) {
    return test::run("Phase 8 video restart lifecycle", [&] {
        const std::string mode = argc > 1 ? argv[1] : "revoke";
        media::VideoUdpTransport transport;
        test::require(transport.start(), "Start transport");
        Sender alice, bob, replacement;
        transport.registerParticipant(1, 10, alice.endpoint);
        transport.registerParticipant(1, 20, bob.endpoint);
        media::VideoFrame old{1, 10, 0, 320, 240, std::vector<std::uint8_t>(80'000, 0x11)};
        auto fresh = old;
        fresh.payload.assign(80'000, 0x22);
        auto other = old;
        other.senderId = 20;
        const auto oldParts = media::serializeVideoFrameDatagrams(old);
        const auto freshParts = media::serializeVideoFrameDatagrams(fresh);
        const auto otherParts = media::serializeVideoFrameDatagrams(other);
        test::require(oldParts.size() == 2, "Two-part fixture");
        alice.send(transport.port(), oldParts.front());
        bob.send(transport.port(), otherParts.front());
        test::require(!transport.receive(20), "Incomplete frames remain pending");
        if (mode == "repeat") {
            transport.registerParticipant(1, 10, alice.endpoint);
            alice.send(transport.port(), oldParts.back());
            const auto result = transport.receive(1000);
            test::require(result && result->payload == old.payload, "Identical registration preserves active frame");
            return;
        }
        Sender* current = &alice;
        if (mode == "endpoint") {
            transport.registerParticipant(1, 10, replacement.endpoint);
            current = &replacement;
        } else if (mode == "close") {
            transport.close();
            test::require(transport.start(), "Restart transport");
            alice.send(transport.port(), media::serializeVideoFrame({1, 10, 7, 2, 2, {1}}));
            test::require(!transport.receive(20), "Close removes previous sender authorization");
            transport.registerParticipant(1, 10, alice.endpoint);
        } else {
            transport.unregisterParticipant(1, 10);
            transport.registerParticipant(1, 10, alice.endpoint);
        }
        current->send(transport.port(), freshParts.back());
        test::require(!transport.receive(20), "Old fragment must not complete a restarted stream's frame");
        current->send(transport.port(), freshParts.front());
        const auto result = transport.receive(1000);
        test::require(result && result->payload == fresh.payload, "Only new stream bytes are assembled");
        if (mode != "close") {
            bob.send(transport.port(), otherParts.back());
            const auto unaffected = transport.receive(1000);
            test::require(unaffected && unaffected->senderId == 20 && unaffected->payload == other.payload,
                          "Other participants retain their pending frames");
        }
    });
}
