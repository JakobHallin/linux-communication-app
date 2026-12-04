#pragma once

#include "audio/audio_packet.h"
#include <netinet/in.h>

namespace client {
    // Consume at most one datagram without blocking. Invalid packets and an
    // empty socket return nullopt; neither may reach the playback decoder.
    std::optional<media::AudioPacket> receiveVoicePacket(
        int socket, const sockaddr_in& relay, std::uint32_t sessionId,
        std::uint32_t ownSenderId);
}
