#ifndef INCLUDE_ROOM_MANAGER_H
#define INCLUDE_ROOM_MANAGER_H

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace server {
    struct Room {
        std::uint32_t id;
        std::string name;
    };

    // Owned by the server control thread. IDs remain stable for its lifetime;
    // rooms are in-memory and names are case-sensitive ASCII identifiers.
    class RoomManager {
    public:
        RoomManager();
        std::optional<Room> create(std::string_view name);
        std::optional<Room> find(std::string_view name) const;
        std::optional<Room> find(std::uint32_t id) const;
        std::vector<Room> list() const;

        // A participant has at most one room. Joining the same room is idempotent;
        // an invalid destination preserves existing membership. Participant 0
        // is invalid. Lists are sorted snapshots; leave also handles disconnect.
        bool join(std::uint32_t participantId, std::uint32_t roomId);
        bool leave(std::uint32_t participantId);
        std::optional<std::uint32_t> roomOf(std::uint32_t participantId) const;
        std::vector<std::uint32_t> participants(std::uint32_t roomId) const;

    private:
        std::map<std::uint32_t, Room> rooms;
        std::map<std::uint32_t, std::uint32_t> memberships;
        std::uint32_t nextId = 2;
    };
}

#endif
