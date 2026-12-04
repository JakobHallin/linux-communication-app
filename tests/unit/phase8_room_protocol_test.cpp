#include "protocol/room_protocol.h"
#include "../support/check.h"

int main() {
    const auto list = room::parseCommand("ROOMS");
    TEST_CHECK(list && list->type == room::CommandType::List);
    const auto create = room::parseCommand("ROOM_CREATE Team_2-chat");
    TEST_CHECK(create && create->type == room::CommandType::Create);
    TEST_CHECK(create->name == "Team_2-chat");
    const auto join = room::parseCommand("ROOM_JOIN 4294967295");
    TEST_CHECK(join && join->type == room::CommandType::Join);
    TEST_CHECK(join->id == UINT32_MAX);
    TEST_CHECK(room::parseCommand("ROOM_JOIN 1")->id == 1);
    TEST_CHECK(room::parseCommand("ROOM_LEAVE")->type == room::CommandType::Leave);
    TEST_CHECK(room::parseCommand("ROOM_PARTICIPANTS")->type == room::CommandType::Participants);
    TEST_CHECK(room::parseCommand("ROOM_WATCH")->type == room::CommandType::Watch);
    TEST_CHECK(room::parseCommand("ROOM_UNWATCH")->type == room::CommandType::Unwatch);
    TEST_CHECK(!room::parseCommand("ROOM_WATCH extra"));
    TEST_CHECK(!room::parseCommand("ROOM_UNWATCH extra"));
    TEST_CHECK(room::parseCommand("ROOM_CREATE " + std::string(32, 'a')));
    TEST_CHECK(!room::parseCommand("ROOM_CREATE " + std::string(33, 'a')));
    for (const auto* invalid : {"", "MSG hello", "ROOM", "ROOMS extra", "ROOM_LEAVE 1",
            "ROOM_PARTICIPANTS 1", "ROOM_JOIN", "ROOM_JOIN ", "ROOM_JOIN 0",
            "ROOM_JOIN -1", "ROOM_JOIN +1", "ROOM_JOIN 4294967296", "ROOM_JOIN 1x",
            "ROOM_JOIN 1 2", "ROOM_JOIN  1", "ROOM_JOIN 1\n", "ROOM_CREATE ",
            "ROOM_CREATE bad name", "ROOM_CREATE bad/name", "ROOM_CREATE bad\tname",
            "ROOM_CREATE bad\nname", "ROOM_CREATE \xff"}) {
        TEST_CHECK(!room::parseCommand(invalid));
    }
    std::cout << "Phase 8 room protocol validation passed\n";
}
