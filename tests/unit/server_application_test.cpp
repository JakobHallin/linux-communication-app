#include "application/server_application.h"
#include "../support/check.h"

#include <algorithm>
#include <string>
#include <vector>

int main() {
    std::vector<server::ApplicationAction> effects;
    server::ServerApplication* active = nullptr;
    bool disconnectOnDelivery = false;
    server::ServerApplication app([&](const server::ApplicationAction& action) -> std::uint16_t {
        effects.push_back(action);
        if (disconnectOnDelivery && std::holds_alternative<server::Deliver>(action)) {
            disconnectOnDelivery = false;
            active->disconnected(std::get<server::Deliver>(action).connection);
        }
        return std::holds_alternative<server::RegisterMedia>(action) ? 12345 : 0;
    });
    active = &app;
    const auto received = [&](server::ConnectionId id, const std::string& message) {
        return std::any_of(effects.begin(), effects.end(), [&](const auto& action) {
            const auto* delivery = std::get_if<server::Deliver>(&action);
            return delivery && delivery->connection == id && delivery->message == message;
        });
    };
    app.connected(100); app.connected(200); app.connected(300);
    TEST_CHECK(!app.frame(300, "MSG before_name"));
    TEST_CHECK(app.frame(100, "NAME Alice"));
    TEST_CHECK(app.frame(200, "NAME Bob"));
    TEST_CHECK(app.frame(300, "NAME Carol"));
    TEST_CHECK(received(100, "WELCOME Alice\n"));
    TEST_CHECK(app.frame(100, "ROOM_WATCH"));
    TEST_CHECK(app.frame(200, "ROOM_CREATE gaming"));
    TEST_CHECK(app.frame(200, "ROOM_JOIN 2"));
    TEST_CHECK(received(100, "ROOM_EVENT 1 LEFT 2 Bob\n"));
    effects.clear();
    TEST_CHECK(app.frame(100, "MSG hello"));
    TEST_CHECK(effects.size() == 1 && received(300, "FROM Alice hello\n"));
    TEST_CHECK(app.frame(200, "VOICE_PORT 4000"));
    TEST_CHECK(received(200, "VOICE_READY 2 2 12345\n"));
    const auto registration = std::find_if(effects.begin(), effects.end(), [](const auto& e) {
        return std::holds_alternative<server::RegisterMedia>(e);
    });
    TEST_CHECK(registration != effects.end());
    TEST_CHECK(std::get<server::RegisterMedia>(*registration).room == 2);
    effects.clear();
    TEST_CHECK(app.frame(200, "ROOM_JOIN 999"));
    TEST_CHECK(effects.size() == 1 && received(200, "ROOM_ERROR NOT_FOUND\n"));
    effects.clear();
    TEST_CHECK(app.frame(200, "ROOM_JOIN 2"));
    TEST_CHECK(effects.size() == 1 && received(200, "ROOM_JOINED 2 gaming\n"));
    effects.clear();
    TEST_CHECK(app.frame(200, "ROOM_JOIN 1"));
    TEST_CHECK(std::holds_alternative<server::RevokeMedia>(effects.at(0)));
    TEST_CHECK(std::get<server::Deliver>(effects.at(1)).message == "ROOM_JOINED 1 general\n");
    effects.clear();
    TEST_CHECK(app.frame(200, "ROOM_LEAVE"));
    TEST_CHECK(std::holds_alternative<server::RevokeMedia>(effects.at(0)));
    TEST_CHECK(app.frame(200, "VIDEO_PORT 4001"));
    TEST_CHECK(received(200, "ROOM_ERROR MEDIA_UNAVAILABLE\n"));
    TEST_CHECK(app.frame(200, "MSG no_room"));
    TEST_CHECK(received(200, "ROOM_ERROR NOT_IN_ROOM\n"));
    TEST_CHECK(app.frame(200, "ROOM_JOIN 1"));
    effects.clear();
    // Queue overflow can re-enter disconnect in the middle of delivery.
    disconnectOnDelivery = true;
    TEST_CHECK(app.frame(200, "ROOM_PARTICIPANTS"));
    TEST_CHECK(std::get<server::RevokeMedia>(effects.at(1)).reason == server::RevokeMedia::Reason::Disconnect);
    TEST_CHECK(std::get<server::CloseTransport>(effects.at(2)).connection == 200);
    TEST_CHECK(!app.frame(200, "MSG disconnected"));
    TEST_CHECK(received(100, "ROOM_EVENT 1 LEFT 2 Bob\n"));
    app.connected(400);
    TEST_CHECK(app.frame(400, "NAME Bob"));
    TEST_CHECK(app.frame(400, "VIDEO_PORT 4001"));
    TEST_CHECK(received(400, "VIDEO_READY 1 4 12345\n"));
    app.clear();
    TEST_CHECK(!app.frame(100, "MSG after_shutdown"));
}
