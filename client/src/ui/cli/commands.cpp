#include "ui/cli/terminal_ui.h"
#include "protocol/room_protocol.h"
#include <ostream>

namespace client {
    std::optional<ClientAction> parseInput(const std::string& line, bool voiceEnabled,
                                          std::ostream& error) {
        using Type = ClientAction::Type;
        if (line == "/rooms") return ClientAction{Type::Rooms, {}};
        if (line == "/watch") return ClientAction{Type::Watch, {}};
        if (line == "/unwatch") return ClientAction{Type::Unwatch, {}};
        if (line == "/leave") return ClientAction{Type::Leave, {}};
        if (line == "/who") return ClientAction{Type::Participants, {}};
        if (line == "/create" || line.starts_with("/create ")) {
            const auto command = room::parseCommand("ROOM_CREATE " +
                (line.size() > 8 ? line.substr(8) : std::string{}));
            if (!command) {
                error << "Usage: /create NAME (1-32 letters, digits, _ or -)\n";
                return std::nullopt;
            }
            return ClientAction{Type::Create, command->name};
        }
        if (line == "/join" || line.starts_with("/join ")) {
            const auto command = room::parseCommand("ROOM_JOIN " +
                (line.size() > 6 ? line.substr(6) : std::string{}));
            if (!command) {
                error << "Usage: /join ID (a positive room number from /rooms)\n";
                return std::nullopt;
            }
            return ClientAction{Type::Join, {}, command->id};
        }
        if (line == "/mute" && voiceEnabled) return ClientAction{Type::Mute, {}};
        return ClientAction{Type::Message, line};
    }

}
