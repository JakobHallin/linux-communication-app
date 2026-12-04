#include "server_application.h"
#include "protocol/chat_protocol.h"

#include <map>
#include <utility>
#include <vector>

namespace server {
    ServerApplication::ServerApplication(Effects effects) : effects(std::move(effects)) {}

    void ServerApplication::connected(ConnectionId connection) {
        sessions.emplace(connection, std::make_shared<Session>(Session{connection, nextParticipant++, {}}));
    }

    void ServerApplication::deliver(ConnectionId connection, std::string message) {
        if (sessions.contains(connection)) effects(Deliver{connection, std::move(message)});
    }

    bool ServerApplication::frame(ConnectionId connection, const std::string& frame) {
        const auto found = sessions.find(connection);
        if (found == sessions.end()) return false;
        const auto session = found->second;
        if (!session->identified) {
            if (!frame.starts_with("NAME ") || !protocol::isValidDisplayName(frame.substr(5))) return false;
            session->name = frame.substr(5);
            if (!rooms.join(session->participant, 1)) return false;
            session->identified = true;
            deliver(connection, "WELCOME " + session->name + "\n");
            if (sessions.contains(connection)) notifyRoom(1, *session, "JOINED");
            return true;
        }
        if (frame.starts_with("ROOM")) {
            const auto command = room::parseCommand(frame);
            if (command) roomCommand(session, *command);
            else deliver(connection, "ROOM_ERROR INVALID_COMMAND\n");
            return true;
        }
        if (!frame.starts_with("MSG ") || frame.size() == 4) {
            auto kind = RegisterMedia::Kind::Voice;
            auto port = protocol::parseVoicePort(frame);
            if (!port) { kind = RegisterMedia::Kind::Video; port = protocol::parseVideoPort(frame); }
            if (!port) return false;
            const auto current = rooms.roomOf(session->participant);
            if (!current) {
                deliver(connection, "ROOM_ERROR MEDIA_UNAVAILABLE\n");
                return true;
            }
            const auto mediaPort = effects(RegisterMedia{connection, kind, *current, session->participant, *port});
            const std::string command = kind == RegisterMedia::Kind::Voice ? "VOICE_READY " : "VIDEO_READY ";
            deliver(connection, command + std::to_string(*current) + " " +
                    std::to_string(session->participant) + " " + std::to_string(mediaPort) + "\n");
            return true;
        }
        if (!rooms.roomOf(session->participant)) {
            deliver(connection, "ROOM_ERROR NOT_IN_ROOM\n");
            return true;
        }
        broadcast(*session, "FROM " + session->name + " " + frame.substr(4) + "\n");
        return true;
    }

    void ServerApplication::roomCommand(const std::shared_ptr<Session>& session,
                                        const room::Command& command) {
        const auto connection = session->connection;
        switch (command.type) {
        case room::CommandType::Watch:
            session->watchingRoom = true;
            deliver(connection, "ROOM_WATCHING\n");
            break;
        case room::CommandType::Unwatch:
            session->watchingRoom = false;
            deliver(connection, "ROOM_UNWATCHED\n");
            break;
        case room::CommandType::List:
            for (const auto& listed : rooms.list())
                deliver(connection, "ROOM " + std::to_string(listed.id) + " " + listed.name + "\n");
            deliver(connection, "ROOMS_END\n");
            break;
        case room::CommandType::Create: {
            const auto created = rooms.create(command.name);
            if (created) deliver(connection, "ROOM_CREATED " + std::to_string(created->id) + " " + created->name + "\n");
            else deliver(connection, "ROOM_ERROR CREATE_FAILED\n");
            break;
        }
        case room::CommandType::Join: {
            const auto destination = rooms.find(command.id);
            if (!destination) { deliver(connection, "ROOM_ERROR NOT_FOUND\n"); break; }
            const auto previous = rooms.roomOf(session->participant);
            if (previous != command.id) effects(RevokeMedia{connection});
            rooms.join(session->participant, command.id);
            deliver(connection, "ROOM_JOINED " + std::to_string(destination->id) + " " + destination->name + "\n");
            if (previous != command.id) {
                if (previous) notifyRoom(*previous, *session, "LEFT");
                if (sessions.contains(connection)) notifyRoom(command.id, *session, "JOINED");
            }
            break;
        }
        case room::CommandType::Leave: {
            const auto previous = rooms.roomOf(session->participant);
            effects(RevokeMedia{connection});
            rooms.leave(session->participant);
            deliver(connection, "ROOM_LEFT\n");
            if (previous) notifyRoom(*previous, *session, "LEFT");
            break;
        }
        case room::CommandType::Participants: {
            const auto current = rooms.roomOf(session->participant);
            if (!current) { deliver(connection, "ROOM_ERROR NOT_IN_ROOM\n"); break; }
            std::map<std::uint32_t, std::string> names;
            for (const auto& [id, peer] : sessions) {
                if (peer->identified && rooms.roomOf(peer->participant) == current)
                    names.emplace(peer->participant, peer->name);
            }
            for (const auto& [id, name] : names)
                deliver(connection, "PARTICIPANT " + std::to_string(id) + " " + name + "\n");
            deliver(connection, "PARTICIPANTS_END " + std::to_string(*current) + "\n");
            break;
        }
        }
    }

    void ServerApplication::notifyRoom(std::uint32_t room, const Session& participant,
                                       const std::string& event) {
        const auto message = "ROOM_EVENT " + std::to_string(room) + " " + event + " " +
            std::to_string(participant.participant) + " " + participant.name + "\n";
        std::vector<ConnectionId> recipients;
        for (const auto& [id, peer] : sessions) {
            if (peer->watchingRoom && peer->participant != participant.participant &&
                rooms.roomOf(peer->participant) == room) recipients.push_back(id);
        }
        for (auto id : recipients) deliver(id, message);
    }

    void ServerApplication::broadcast(const Session& sender, const std::string& message) {
        std::vector<ConnectionId> recipients;
        for (const auto& [id, peer] : sessions) {
            if (id != sender.connection && peer->identified &&
                rooms.roomOf(peer->participant) == rooms.roomOf(sender.participant)) recipients.push_back(id);
        }
        for (auto id : recipients) deliver(id, message);
    }

    void ServerApplication::disconnected(ConnectionId connection) {
        const auto found = sessions.find(connection);
        if (found == sessions.end()) return;
        const auto session = found->second;
        const auto previous = rooms.roomOf(session->participant);
        rooms.leave(session->participant);
        effects(RevokeMedia{connection, RevokeMedia::Reason::Disconnect});
        effects(CloseTransport{connection});
        sessions.erase(connection);
        if (previous) notifyRoom(*previous, *session, "LEFT");
    }

    void ServerApplication::clear() {
        // Shutdown emits no room events, matching the original cleanup path.
        for (const auto& [id, session] : sessions) {
            rooms.leave(session->participant);
            effects(RevokeMedia{id});
        }
        sessions.clear();
    }
}
