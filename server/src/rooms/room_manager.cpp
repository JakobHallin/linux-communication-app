#include "rooms/room_manager.h"

#include <limits>

namespace server {
    bool RoomManager::join(std::uint32_t participantId, std::uint32_t roomId) {
        if (participantId == 0 || !rooms.contains(roomId)) return false;
        memberships.insert_or_assign(participantId, roomId);
        return true;
    }

    bool RoomManager::leave(std::uint32_t participantId) {
        return memberships.erase(participantId) != 0;
    }

    std::optional<std::uint32_t> RoomManager::roomOf(std::uint32_t participantId) const {
        const auto found = memberships.find(participantId);
        if (found == memberships.end()) return std::nullopt;
        return found->second;
    }

    std::vector<std::uint32_t> RoomManager::participants(std::uint32_t roomId) const {
        std::vector<std::uint32_t> result;
        for (const auto& [participantId, membershipRoomId] : memberships) {
            if (membershipRoomId == roomId) result.push_back(participantId);
        }
        return result;
    }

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
