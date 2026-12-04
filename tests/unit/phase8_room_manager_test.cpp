#include "rooms/room_manager.h"
#include "../support/check.h"

#include <iostream>
#include <string>

int main() {
    server::RoomManager rooms;
    const auto general = rooms.find("general");
    TEST_CHECK(general.has_value());
    TEST_CHECK(general->id == 1);
    TEST_CHECK(general->name == "general");
    TEST_CHECK(rooms.list().size() == 1);

    const auto gaming = rooms.create("gaming");
    const auto work = rooms.create("work");
    TEST_CHECK(gaming.has_value());
    TEST_CHECK(work.has_value());
    TEST_CHECK(gaming->id != general->id);
    TEST_CHECK(work->id != gaming->id);
    TEST_CHECK(rooms.find("gaming")->id == gaming->id);
    TEST_CHECK(rooms.find(gaming->id)->name == "gaming");
    TEST_CHECK(!rooms.find("missing").has_value());
    TEST_CHECK(!rooms.find(0).has_value());

    // Failed creations must leave the registry and existing IDs unchanged.
    TEST_CHECK(!rooms.create("general").has_value());
    TEST_CHECK(!rooms.create("gaming").has_value());
    for (const std::string invalid : {std::string{}, std::string(33, 'x'),
             std::string("two words"), std::string("bad\nname"),
             std::string("bad/name"), std::string("bad\rname"),
             std::string("bad\tname"), std::string("\xff", 1)}) {
        TEST_CHECK(!rooms.create(invalid).has_value());
    }
    TEST_CHECK(rooms.list().size() == 3);
    TEST_CHECK(rooms.find("gaming")->id == gaming->id);
    const auto valid = rooms.create("Team_2-chat");
    TEST_CHECK(valid.has_value());
    TEST_CHECK(valid->id == work->id + 1);
    TEST_CHECK(rooms.create(std::string(32, 'a')).has_value());
    TEST_CHECK(rooms.create("Gaming").has_value()); // Names are case-sensitive.

    const auto listed = rooms.list();
    TEST_CHECK(listed.front().id == general->id);
    for (std::size_t i = 1; i < listed.size(); ++i)
        TEST_CHECK(listed[i - 1].id < listed[i].id);

    // Independent server registries start with the same default room.
    server::RoomManager fresh;
    TEST_CHECK(fresh.list().size() == 1);
    TEST_CHECK(fresh.find("general")->id == 1);
    std::cout << "Phase 8 room creation and stable IDs passed\n";
}
