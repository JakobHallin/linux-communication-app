#include "../support/tcp_test_support.h"
#include "network/text_client.h"

namespace {
    void expect(client::TextClient& client, const std::string& expected) {
        const auto actual = client.receiveLine(1000);
        test::require(actual == expected, "Expected '" + expected + "', received '" +
                      actual.value_or("<no line>") + "'");
    }
}

int main() {
    return test::run("Phase 8 text client room controls", [] {
        test::RunningServer fixture;
        test::require(test::waitFor([&] { return fixture.server.port() != 0; }),
                      "Server did not start");
        client::TextClient alice("127.0.0.1", fixture.server.port());
        test::require(!alice.listRooms(), "Disconnected client must reject commands");
        test::require(alice.connectToServer() && alice.sendName("Alice"), "Connect Alice");
        expect(alice, "WELCOME Alice");
        test::require(alice.watchRoom(true), "Subscribe to membership events");
        expect(alice, "ROOM_WATCHING");
        test::require(alice.watchRoom(false), "Unsubscribe from membership events");
        expect(alice, "ROOM_UNWATCHED");
        test::require(alice.listRooms(), "Send room list command");
        expect(alice, "ROOM 1 general");
        expect(alice, "ROOMS_END");
        test::require(!alice.createRoom("bad\nROOM_LEAVE"), "Reject command injection");
        test::require(!alice.createRoom("bad name"), "Reject invalid room name");
        test::require(!alice.joinRoom(0), "Reject invalid room ID");
        test::require(alice.createRoom("work"), "Create room");
        expect(alice, "ROOM_CREATED 2 work");
        test::require(alice.joinRoom(2), "Join room");
        expect(alice, "ROOM_JOINED 2 work");
        test::require(alice.listParticipants(), "List participants");
        expect(alice, "PARTICIPANT 1 Alice");
        expect(alice, "PARTICIPANTS_END 2");
        test::require(alice.listRooms(), "List both rooms");
        expect(alice, "ROOM 1 general");
        expect(alice, "ROOM 2 work");
        expect(alice, "ROOMS_END");
        test::require(alice.leaveRoom(), "Leave room");
        expect(alice, "ROOM_LEFT");
        test::require(alice.joinRoom(1), "Rejoin general");
        expect(alice, "ROOM_JOINED 1 general");
        alice.close();
        test::require(test::waitFor([&] { return fixture.server.activeConnectionCount() == 0; }),
                      "Disconnect was not processed");
        test::require(alice.connectToServer() && alice.sendName("Alice"), "Reconnect Alice");
        expect(alice, "WELCOME Alice");
        test::require(alice.listParticipants(), "List after reconnect");
        expect(alice, "PARTICIPANT 2 Alice");
        expect(alice, "PARTICIPANTS_END 1");
    });
}
