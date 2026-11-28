#include "room_manager.h"

#include <limits>

namespace http {
    RoomManager::RoomManager() {
        rooms.emplace(1, Room{1, "general"});
    }

    std::optional<Room> RoomManager::create(std::string_view name) {
        if (name.empty() || name.size() > 32 || find(name) ||
            nextId == std::numeric_limits<std::uint32_t>::max()) {
            return std::nullopt;
        }
        for (const unsigned char character : name) {
            if (!((character >= 'a' && character <= 'z') ||
                  (character >= 'A' && character <= 'Z') ||
                  (character >= '0' && character <= '9') ||
                  character == '_' || character == '-')) {
                return std::nullopt;
            }
        }
        Room room{nextId, std::string(name)};
        rooms.emplace(nextId, room);
        ++nextId;
        return room;
    }

    std::optional<Room> RoomManager::find(std::string_view name) const {
        for (const auto& [id, room] : rooms) {
            if (room.name == name) return room;
        }
        return std::nullopt;
    }

    std::optional<Room> RoomManager::find(std::uint32_t id) const {
        const auto found = rooms.find(id);
        if (found == rooms.end()) return std::nullopt;
        return found->second;
    }

    std::vector<Room> RoomManager::list() const {
        std::vector<Room> result;
        result.reserve(rooms.size());
        for (const auto& [id, room] : rooms) result.push_back(room);
        return result;
    }
}
