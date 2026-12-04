#include "audio/voice_packet_receiver.h"
#include <array>
#include <sys/socket.h>

namespace client {
    std::optional<media::AudioPacket> receiveVoicePacket(
        int socket, const sockaddr_in& relay, std::uint32_t sessionId,
        std::uint32_t ownSenderId) {
        std::array<std::uint8_t, media::maximumAudioPacketBytes> buffer{};
        sockaddr_in source{};
        socklen_t length = sizeof(source);
        const auto count = recvfrom(socket, buffer.data(), buffer.size(), MSG_DONTWAIT | MSG_TRUNC,
                                   reinterpret_cast<sockaddr*>(&source), &length);
        if (count <= 0 || static_cast<std::size_t>(count) > buffer.size() ||
            length != sizeof(source) || source.sin_family != AF_INET || relay.sin_family != AF_INET ||
            source.sin_addr.s_addr != relay.sin_addr.s_addr || source.sin_port != relay.sin_port)
            return std::nullopt;
        const std::vector<std::uint8_t> bytes(buffer.begin(), buffer.begin() + count);
        const auto packet = media::deserializeAudioPacket(bytes);
        if (!packet || packet->sessionId != sessionId || packet->senderId == ownSenderId)
            return std::nullopt;
        return packet;
    }
}
