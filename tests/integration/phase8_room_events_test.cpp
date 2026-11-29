#include "../support/tcp_test_support.h"

namespace {
    void command(int fd, const std::string& request, const std::string& response) {
        test::require(test::sendAll(fd, request + "\n"), "Send " + request);
        test::expectLine(fd, response, request);
    }
    void quiet(int fd) {
        pollfd descriptor{fd, POLLIN, 0};
        test::require(poll(&descriptor, 1, 100) == 0, "No unexpected room event");
    }
}
int main() {
    return test::run("Phase 8 room membership events", [] {
        test::RunningServer fixture;
        test::require(test::waitFor([&] { return fixture.server.port() != 0; }), "Server startup");
        test::ClientSocket alice(test::connectClient(fixture.server.port()));
        command(alice.get(), "NAME Alice", "WELCOME Alice");
        command(alice.get(), "ROOM_WATCH", "ROOM_WATCHING");
        command(alice.get(), "ROOM_WATCH extra", "ROOM_ERROR INVALID_COMMAND");
        test::ClientSocket bob(test::connectClient(fixture.server.port()));
        command(bob.get(), "NAME Bob", "WELCOME Bob");
        test::expectLine(alice.get(), "ROOM_EVENT 1 JOINED 2 Bob", "New member");
        command(bob.get(), "ROOM_CREATE gaming", "ROOM_CREATED 2 gaming");
        command(bob.get(), "ROOM_JOIN 2", "ROOM_JOINED 2 gaming");
        test::expectLine(alice.get(), "ROOM_EVENT 1 LEFT 2 Bob", "Switch leaves old room");
        command(bob.get(), "ROOM_WATCH", "ROOM_WATCHING");
        test::ClientSocket carol(test::connectClient(fixture.server.port()));
        command(carol.get(), "NAME Carol", "WELCOME Carol");
        test::expectLine(alice.get(), "ROOM_EVENT 1 JOINED 3 Carol", "General join");
        quiet(bob.get());
        command(carol.get(), "ROOM_JOIN 2", "ROOM_JOINED 2 gaming");
        test::expectLine(alice.get(), "ROOM_EVENT 1 LEFT 3 Carol", "General leave");
        test::expectLine(bob.get(), "ROOM_EVENT 2 JOINED 3 Carol", "Gaming join");
        command(carol.get(), "ROOM_JOIN 2", "ROOM_JOINED 2 gaming");
        command(carol.get(), "ROOM_JOIN 999", "ROOM_ERROR NOT_FOUND");
        quiet(bob.get());
        carol.reset();
        test::expectLine(bob.get(), "ROOM_EVENT 2 LEFT 3 Carol", "Abrupt disconnect");
        quiet(alice.get());
        command(bob.get(), "ROOM_JOIN 1", "ROOM_JOINED 1 general");
        test::expectLine(alice.get(), "ROOM_EVENT 1 JOINED 2 Bob", "Return");
        command(alice.get(), "ROOM_UNWATCH", "ROOM_UNWATCHED");
        command(bob.get(), "ROOM_LEAVE", "ROOM_LEFT");
        quiet(alice.get());
        quiet(bob.get());
        command(alice.get(), "ROOM_WATCH", "ROOM_WATCHING");
        command(bob.get(), "ROOM_JOIN 1", "ROOM_JOINED 1 general");
        test::expectLine(alice.get(), "ROOM_EVENT 1 JOINED 2 Bob", "Resubscribe");
        command(bob.get(), "ROOM_LEAVE", "ROOM_LEFT");
        test::expectLine(alice.get(), "ROOM_EVENT 1 LEFT 2 Bob", "Explicit leave");
        command(bob.get(), "ROOM_LEAVE", "ROOM_LEFT");
        quiet(alice.get());
    });
}
