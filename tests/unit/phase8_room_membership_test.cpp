#include "rooms/room_manager.h"
#include "../support/check.h"

#include <cstdint>
#include <iostream>
#include <vector>

int main() {
    server::RoomManager rooms;
    const auto general = rooms.find("general");
    const auto gaming = rooms.create("gaming");
    TEST_CHECK(general.has_value());
    TEST_CHECK(gaming.has_value());

    // Joining registers one participant exactly once, in one room.
    TEST_CHECK(!rooms.roomOf(10).has_value());
    TEST_CHECK(rooms.participants(general->id).empty());
    TEST_CHECK(!rooms.join(10, 0));
    TEST_CHECK(!rooms.join(10, gaming->id + 100));
    TEST_CHECK(!rooms.roomOf(10).has_value());
    TEST_CHECK(!rooms.leave(0));
    TEST_CHECK(rooms.join(10, general->id));
    TEST_CHECK(rooms.roomOf(10) == general->id);
    TEST_CHECK(rooms.participants(general->id) == std::vector<std::uint32_t>{10});
    TEST_CHECK(rooms.join(10, general->id));
    TEST_CHECK(rooms.participants(general->id) == std::vector<std::uint32_t>{10});

    // Participant lists are deterministic and scoped to their room.
    TEST_CHECK(rooms.join(30, general->id));
    TEST_CHECK(rooms.join(20, general->id));
    TEST_CHECK(rooms.join(40, gaming->id));
    TEST_CHECK(rooms.participants(general->id) ==
               (std::vector<std::uint32_t>{10, 20, 30}));
    TEST_CHECK(rooms.participants(gaming->id) == std::vector<std::uint32_t>{40});

    // Switching is one membership update: no simultaneous old/new membership.
    TEST_CHECK(rooms.join(10, gaming->id));
    TEST_CHECK(rooms.roomOf(10) == gaming->id);
    TEST_CHECK(rooms.participants(general->id) == (std::vector<std::uint32_t>{20, 30}));
    TEST_CHECK(rooms.participants(gaming->id) == (std::vector<std::uint32_t>{10, 40}));

    // Invalid destinations must not remove existing membership.
    TEST_CHECK(!rooms.join(10, 0));
    TEST_CHECK(!rooms.join(10, gaming->id + 100));
    TEST_CHECK(rooms.roomOf(10) == gaming->id);
    TEST_CHECK(rooms.participants(gaming->id) == (std::vector<std::uint32_t>{10, 40}));
    TEST_CHECK(!rooms.join(0, general->id));
    TEST_CHECK(!rooms.roomOf(0).has_value());
    TEST_CHECK(rooms.participants(0).empty());
    TEST_CHECK(rooms.participants(gaming->id + 100).empty());

    // Leave is also the registry's disconnect cleanup operation.
    TEST_CHECK(rooms.leave(10));
    TEST_CHECK(!rooms.roomOf(10).has_value());
    TEST_CHECK(rooms.participants(gaming->id) == std::vector<std::uint32_t>{40});
    TEST_CHECK(!rooms.leave(10));
    TEST_CHECK(!rooms.leave(999));
    TEST_CHECK(rooms.roomOf(20) == general->id);
    TEST_CHECK(rooms.roomOf(40) == gaming->id);
    TEST_CHECK(rooms.join(10, general->id));
    TEST_CHECK(rooms.roomOf(10) == general->id);

    // Removing the last participant keeps the room available for reuse.
    TEST_CHECK(rooms.leave(40));
    TEST_CHECK(rooms.participants(gaming->id).empty());
    TEST_CHECK(rooms.find(gaming->id).has_value());
    TEST_CHECK(rooms.join(40, gaming->id));

    // Caller-owned list snapshots cannot mutate membership.
    auto snapshot = rooms.participants(general->id);
    TEST_CHECK(rooms.leave(30));
    TEST_CHECK(snapshot == (std::vector<std::uint32_t>{10, 20, 30}));
    TEST_CHECK(rooms.join(30, general->id));
    snapshot.clear();
    TEST_CHECK(rooms.participants(general->id) ==
               (std::vector<std::uint32_t>{10, 20, 30}));
    server::RoomManager other;
    TEST_CHECK(other.participants(1).empty());
    TEST_CHECK(!other.roomOf(10).has_value());
    std::cout << "Phase 8 membership, switching, and cleanup passed\n";
}
