#include "../support/tcp_test_support.h"

namespace {
    void command(int socket, const std::string& frame, const std::string& response) {
        test::require(test::sendAll(socket, frame + "\n"), "Send " + frame);
        test::expectLine(socket, response, frame);
    }

    void quiet(int socket, const std::string& step) {
        pollfd descriptor{socket, POLLIN, 0};
        test::require(poll(&descriptor, 1, 100) == 0, step);
    }
}

int main() {
    return test::run("Phase 8 room commands and text isolation", [] {
        test::RunningServer fixture;
        test::require(test::waitFor([&] { return fixture.server.port() != 0; }),
                      "Server did not start");
        test::ClientSocket alice(test::connectClient(fixture.server.port()));
        test::ClientSocket bob(test::connectClient(fixture.server.port()));
        test::ClientSocket carol(test::connectClient(fixture.server.port()));
        command(alice.get(), "NAME Alice", "WELCOME Alice");
        command(bob.get(), "NAME Bob", "WELCOME Bob");
        command(carol.get(), "NAME Carol", "WELCOME Carol");

        command(alice.get(), "ROOMS", "ROOM 1 general");
        test::expectLine(alice.get(), "ROOMS_END", "Initial room list");
        command(alice.get(), "ROOM_CREATE gaming", "ROOM_CREATED 2 gaming");
        command(alice.get(), "ROOM_CREATE gaming", "ROOM_ERROR CREATE_FAILED");
        for (const auto* invalid : {"ROOM_JOIN 0", "ROOM_JOIN -1", "ROOM_JOIN +2",
                                   "ROOM_JOIN 4294967296", "ROOM_JOIN 2 extra",
                                   "ROOM_JOIN", "ROOMS extra", "ROOM_CREATE bad name"}) {
            command(alice.get(), invalid, "ROOM_ERROR INVALID_COMMAND");
        }
        command(alice.get(), "ROOM_JOIN 999", "ROOM_ERROR NOT_FOUND");
        command(alice.get(), "ROOM_PARTICIPANTS", "PARTICIPANT 1 Alice");
        test::expectLine(alice.get(), "PARTICIPANT 2 Bob", "Default room membership");
        test::expectLine(alice.get(), "PARTICIPANT 3 Carol", "Default room membership");
        test::expectLine(alice.get(), "PARTICIPANTS_END 1", "Default room membership");

        // Split and coalesced commands use the same streaming parser as chat.
        test::require(test::sendAll(alice.get(), "ROOM_JO"), "Split command prefix");
        quiet(alice.get(), "Incomplete command must not receive a reply");
        test::require(test::sendAll(alice.get(), "IN 2\nROOM_JOIN 2\n"), "Finish join");
        test::expectLine(alice.get(), "ROOM_JOINED 2 gaming", "Switch acknowledgement");
        test::expectLine(alice.get(), "ROOM_JOINED 2 gaming", "Idempotent join");
        command(bob.get(), "ROOM_JOIN 2", "ROOM_JOINED 2 gaming");
        command(alice.get(), "ROOM_PARTICIPANTS", "PARTICIPANT 1 Alice");
        test::expectLine(alice.get(), "PARTICIPANT 2 Bob", "Room participant list");
        test::expectLine(alice.get(), "PARTICIPANTS_END 2", "Room participant list");

        test::require(test::sendAll(alice.get(), "MSG gaming only\n"), "Send room text");
        test::expectLine(bob.get(), "FROM Alice gaming only", "Same-room delivery");
        quiet(carol.get(), "Gaming text leaked into general");
        test::require(test::sendAll(carol.get(), "MSG general only\n"), "Send general text");
        quiet(alice.get(), "General text leaked into gaming");
        quiet(bob.get(), "General text leaked into gaming");

        command(alice.get(), "VOICE_PORT 12345", "ROOM_ERROR MEDIA_UNAVAILABLE");
        command(alice.get(), "VIDEO_PORT 12345", "ROOM_ERROR MEDIA_UNAVAILABLE");
        command(alice.get(), "ROOM_JOIN 999", "ROOM_ERROR NOT_FOUND");
        test::require(test::sendAll(bob.get(), "MSG still gaming\n"), "Send after invalid join");
        test::expectLine(alice.get(), "FROM Bob still gaming", "Failed join preserves room");

        command(bob.get(), "ROOM_LEAVE", "ROOM_LEFT");
        command(bob.get(), "ROOM_LEAVE", "ROOM_LEFT");
        command(bob.get(), "ROOM_PARTICIPANTS", "ROOM_ERROR NOT_IN_ROOM");
        command(bob.get(), "MSG nowhere", "ROOM_ERROR NOT_IN_ROOM");
        command(bob.get(), "VOICE_PORT 12345", "ROOM_ERROR MEDIA_UNAVAILABLE");
        test::require(test::sendAll(alice.get(), "MSG after leave\n"), "Send after leave");
        quiet(bob.get(), "Left participant received room text");
        command(bob.get(), "ROOM_JOIN 2", "ROOM_JOINED 2 gaming");
        bob.reset();
        test::require(test::waitFor([&] { return fixture.server.activeConnectionCount() == 2; }),
                      "Disconnect was not processed");
        command(alice.get(), "ROOM_PARTICIPANTS", "PARTICIPANT 1 Alice");
        test::expectLine(alice.get(), "PARTICIPANTS_END 2", "Disconnect removes membership");
        command(alice.get(), "ROOM_JOIN 1", "ROOM_JOINED 1 general");
        test::require(test::sendAll(alice.get(), "MSG back\n"), "Send after return");
        test::expectLine(carol.get(), "FROM Alice back", "Return to general");

        // Until media room switching is implemented, active registrations keep
        // their room and cannot leave or switch into a text-only room.
        test::require(test::sendAll(carol.get(), "VOICE_PORT 12345\n"), "Register voice");
        test::expectLine(carol.get(), "VOICE_READY 1 3 " +
                         std::to_string(fixture.server.mediaPort()), "Voice registration");
        command(carol.get(), "ROOM_JOIN 2", "ROOM_ERROR MEDIA_ACTIVE");
        command(carol.get(), "ROOM_LEAVE", "ROOM_ERROR MEDIA_ACTIVE");
        command(carol.get(), "ROOM_JOIN 1", "ROOM_JOINED 1 general");
        test::require(test::sendAll(alice.get(), "VIDEO_PORT 12345\n"), "Register video");
        test::expectLine(alice.get(), "VIDEO_READY 1 1 " +
                         std::to_string(fixture.server.videoMediaPort()), "Video registration");
        command(alice.get(), "ROOM_JOIN 2", "ROOM_ERROR MEDIA_ACTIVE");
        command(alice.get(), "ROOM_LEAVE", "ROOM_ERROR MEDIA_ACTIVE");
    });
}
