#pragma once

#include "chat_protocol.h"
#include "unique_fd.h"

#include <cstdint>
#include <deque>
#include <netinet/in.h>
#include <string>

namespace server {
    struct Connection {
        Connection(int fd, const sockaddr_in& peer, std::uint64_t id,
                   std::uint32_t sender)
            : socket(fd), peerAddress(peer), id(id), senderId(sender) {}

        UniqueFd socket;
        sockaddr_in peerAddress{};
        const std::uint64_t id;
        std::uint32_t sessionId = 1;
        std::uint32_t senderId;
        char buffer[1024]{};
        ChatFrameParser parser;
        std::string name;
        std::deque<std::string> outgoing;
        std::size_t outgoingBytes = 0;
        bool identified = false;
        bool watchingRoom = false;
        bool voiceRegistered = false;
        bool videoRegistered = false;
        std::size_t sendOffset = 0;
        bool sendInFlight = false;
        bool closing = false;
        std::size_t outstandingOperations = 0;
    };
}
