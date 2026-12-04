#include "network/text_client.h"
#include "audio/audio_codec.h"
#include "audio/audio_packet.h"
#include "audio/audio_stream_mixer.h"

#include <arpa/inet.h>
#include <chrono>
#include <cmath>
#include <iostream>
#include <map>
#include <memory>
#include <poll.h>
#include <set>
#include <stdexcept>
#include <sys/socket.h>
#include <unistd.h>

namespace {
void require(bool condition, const char* step) {
    if (!condition) throw std::runtime_error(step);
}
struct Socket {
    int fd = socket(AF_INET, SOCK_DGRAM, 0);
    ~Socket() { if (fd >= 0) close(fd); }
};
}

#include "phase5_network_restart.h"

// Hardware-free protocol peer for the opt-in separate-IP scenario.
int main(int argc, char** argv) {
    const std::string name = argc == 4 ? argv[2] : "unknown";
    try {
        require(argc == 4, "usage: phase5_network_peer SERVER_IPV4 Alice|Bob|Carol STAGE_DIRECTORY");
        require(name == "Alice" || name == "Bob" || name == "Carol", "invalid role");
        const bool sendsAudio = name != "Carol";
        Socket udp;
        require(udp.fd >= 0, "create UDP socket");
        sockaddr_in local{};
        local.sin_family = AF_INET;
        local.sin_addr.s_addr = htonl(INADDR_ANY);
        require(bind(udp.fd, reinterpret_cast<sockaddr*>(&local), sizeof(local)) == 0,
                "bind UDP socket");
        socklen_t length = sizeof(local);
        require(getsockname(udp.fd, reinterpret_cast<sockaddr*>(&local), &length) == 0,
                "read UDP port");
        client::TextClient tcp(argv[1], 8080);
        require(tcp.connectToServer(), "TCP connect");
        require(tcp.sendName(name), "name handshake send");
        require(tcp.receiveLine(2000) == "WELCOME " + name, "name handshake reply");
        const auto ready = tcp.registerVoice(ntohs(local.sin_port), 2000);
        require(ready.has_value(), "voice registration");
        sockaddr_in relay{};
        relay.sin_family = AF_INET;
        relay.sin_port = htons(ready->mediaPort);
        require(inet_pton(AF_INET, argv[1], &relay.sin_addr) == 1, "server IPv4");
        media::OpusCodec encoder;
        media::AudioStreamMixer mixer;
        std::map<std::uint32_t, std::unique_ptr<media::OpusCodec>> decoders;
        std::map<std::uint32_t, std::uint32_t> lastSequence;
        std::set<std::string> textPeers;
        std::vector<std::int16_t> samples(media::OpusCodec::frameSamples);
        const double frequency = name == "Alice" ? 440.0 : 660.0;
        for (std::size_t i = 0; i < samples.size(); ++i)
            samples[i] = static_cast<std::int16_t>(4000 * std::sin(
                2 * 3.141592653589793 * frequency * i / media::OpusCodec::sampleRate));
        const auto payload = encoder.encode(samples);
        std::uint32_t sequence = 0;
        const auto start = std::chrono::steady_clock::now();
        auto nextSend = start;
        auto nextText = start;
        while (std::chrono::steady_clock::now() - start < std::chrono::seconds(8)) {
            const auto now = std::chrono::steady_clock::now();
            if (now >= nextText) {
                require(tcp.sendMessage("network-check"), "send concurrent text");
                nextText = now + std::chrono::milliseconds(250);
            }
            if (now >= nextSend) {
                if (sendsAudio) {
                    const auto bytes = media::serializeAudioPacket({
                        ready->sessionId, ready->senderId, sequence++, payload});
                    require(sendto(udp.fd, bytes.data(), bytes.size(), 0,
                        reinterpret_cast<sockaddr*>(&relay), sizeof(relay)) ==
                        static_cast<ssize_t>(bytes.size()), "send Opus datagram");
                }
                nextSend = now + std::chrono::milliseconds(20);
            }
            const auto line = tcp.receiveLine(1);
            if (line) {
                for (const auto* peer : {"Alice", "Bob", "Carol"})
                    if (*line == std::string("FROM ") + peer + " network-check")
                        textPeers.insert(peer);
            }
            pollfd descriptor{udp.fd, POLLIN, 0};
            require(poll(&descriptor, 1, 5) >= 0, "poll UDP");
            if (!(descriptor.revents & POLLIN)) continue;
            std::vector<std::uint8_t> bytes(media::maximumAudioPacketBytes);
            sockaddr_in source{};
            socklen_t sourceLength = sizeof(source);
            const auto count = recvfrom(udp.fd, bytes.data(), bytes.size(), 0,
                reinterpret_cast<sockaddr*>(&source), &sourceLength);
            require(count > 0, "receive UDP");
            require(source.sin_addr.s_addr == relay.sin_addr.s_addr &&
                    source.sin_port == relay.sin_port, "relay source endpoint");
            bytes.resize(static_cast<std::size_t>(count));
            const auto packet = media::deserializeAudioPacket(bytes);
            require(packet.has_value(), "parse audio packet");
            require(packet->sessionId == ready->sessionId &&
                    packet->senderId != ready->senderId, "session and sender isolation");
            const auto previous = lastSequence.find(packet->senderId);
            require(previous == lastSequence.end() || packet->sequence > previous->second,
                    "sequence progression on loss-free bridge");
            lastSequence[packet->senderId] = packet->sequence;
            auto& decoder = decoders[packet->senderId];
            if (!decoder) decoder = std::make_unique<media::OpusCodec>();
            const auto decoded = decoder->decode(packet->payload);
            require(decoded.has_value() && decoded->size() == samples.size(), "decode Opus");
            require(mixer.submit(packet->senderId, *decoded), "submit decoded stream");
            const auto mixed = mixer.mix();
            bool audible = false;
            for (auto sample : mixed) audible |= std::abs(static_cast<int>(sample)) > 20;
            require(audible, "non-silent decoded mix");
        }
        require(textPeers.size() == 2, "text from both other clients");
        require(decoders.size() == (sendsAudio ? 1U : 2U), "expected audio sender count");
        network_test::restart(tcp, udp.fd, ntohs(local.sin_port), relay, *ready,
                              name, payload, argv[3]);
        tcp.close();
        std::cout << name << ": PASS handshake, text, Opus relay, sender isolation, sequence, decode/mix\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << name << ": FAIL " << error.what() << '\n';
        return 1;
    }
}
