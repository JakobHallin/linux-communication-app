#pragma once

#include "rooms/room_manager.h"
#include "protocol/room_protocol.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <variant>

namespace server {
    using ConnectionId = std::uint64_t;
    struct Deliver { ConnectionId connection; std::string message; };
    struct RevokeMedia {
        enum class Reason { RoomChange, Disconnect };
        ConnectionId connection;
        Reason reason = Reason::RoomChange;
    };
    struct CloseTransport { ConnectionId connection; };
    struct RegisterMedia {
        enum class Kind { Voice, Video };
        ConnectionId connection;
        Kind kind;
        std::uint32_t room;
        std::uint32_t participant;
        std::uint16_t port;
    };
    using ApplicationAction = std::variant<Deliver, RevokeMedia, CloseTransport, RegisterMedia>;

    // Control-thread only. Effects execute synchronously, without application
    // locks. Delivery may re-enter disconnected() on queue overflow. The result
    // of RegisterMedia is the listening UDP port; other actions return zero.
    class ServerApplication {
    public:
        using Effects = std::function<std::uint16_t(const ApplicationAction&)>;
        explicit ServerApplication(Effects effects);
        void connected(ConnectionId connection);
        bool frame(ConnectionId connection, const std::string& frame);
        void disconnected(ConnectionId connection);
        void clear();
    private:
        struct Session {
            const ConnectionId connection;
            const std::uint32_t participant;
            std::string name;
            bool identified = false;
            bool watchingRoom = false;
        };
        void deliver(ConnectionId connection, std::string message);
        void roomCommand(const std::shared_ptr<Session>& session, const room::Command& command);
        void broadcast(const Session& sender, const std::string& message);
        void notifyRoom(std::uint32_t room, const Session& participant, const std::string& event);

        Effects effects;
        RoomManager rooms;
        std::uint32_t nextParticipant = 1;
        // Shared retention protects a handler during synchronous disconnect;
        // this registry is the sole mutable session authority.
        std::unordered_map<ConnectionId, std::shared_ptr<Session>> sessions;
    };
}
