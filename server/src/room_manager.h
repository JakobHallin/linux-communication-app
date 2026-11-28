#ifndef INCLUDE_ROOM_MANAGER_H
#define INCLUDE_ROOM_MANAGER_H

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace http {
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

    private:
        std::map<std::uint32_t, Room> rooms;
        std::uint32_t nextId = 2;
    };
}

#endif
