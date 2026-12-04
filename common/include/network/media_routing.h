#pragma once

#include <cstdint>
#include <netinet/in.h>
#include <ranges>
#include <unordered_map>

namespace media {
    using EndpointMap = std::unordered_map<std::uint32_t, sockaddr_in>;
    using ParticipantEndpoints = std::unordered_map<std::uint32_t, EndpointMap>;

    // Audio's endpoint-free registerSender API intentionally permits a missing
    // endpoint; server registrations and every video fragment require matching
    // the registered source. Authorization of the sender is checked separately.
    inline bool allowsMediaSource(const ParticipantEndpoints& endpoints,
                                  std::uint32_t sessionId, std::uint32_t senderId,
                                  const sockaddr_in& source, bool allowMissing) {
        const auto session = endpoints.find(sessionId);
        if (session == endpoints.end()) return allowMissing;
        const auto sender = session->second.find(senderId);
        if (sender == session->second.end()) return allowMissing;
        return sender->second.sin_addr.s_addr == source.sin_addr.s_addr &&
               sender->second.sin_port == source.sin_port;
    }

    inline const EndpointMap& sessionEndpoints(const ParticipantEndpoints& endpoints,
                                               std::uint32_t sessionId) {
        static const EndpointMap empty;
        const auto session = endpoints.find(sessionId);
        return session == endpoints.end() ? empty : session->second;
    }

    // Borrowed view: retain the existing transport lock throughout iteration.
    // No additional registry, copy or allocation on the forwarding path.
    inline auto mediaRecipients(const ParticipantEndpoints& endpoints,
                                std::uint32_t sessionId, std::uint32_t senderId) {
        return sessionEndpoints(endpoints, sessionId)
            | std::views::filter([senderId](const auto& entry) { return entry.first != senderId; })
            | std::views::values;
    }
}
