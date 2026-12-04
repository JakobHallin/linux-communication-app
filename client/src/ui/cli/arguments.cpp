#include "ui/cli/terminal_ui.h"
#include "protocol/room_protocol.h"
#include <ostream>

namespace client {
std::optional<ClientConfiguration> parseArguments(int argc, char** argv, std::ostream& error) {
    ClientConfiguration configuration;
    configuration.host = argc > 1 ? argv[1] : "127.0.0.1";
    configuration.port = argc > 2 ? static_cast<std::uint16_t>(std::stoul(argv[2])) : 8080;
    configuration.name = argc > 3 ? argv[3] : "Client";
    for (int argument = 4; argument < argc; ++argument) {
        const std::string option = argv[argument];
        if (option == "--room") {
            const auto command = room::parseCommand("ROOM_JOIN " +
                (argument + 1 < argc ? std::string(argv[++argument]) : std::string{}));
            if (!command) {
                error << "Usage: --room ID (a positive room number from /rooms)\n";
                return std::nullopt;
            }
            configuration.initialRoom = command->id;
        } else if (option == "--voice") {
            configuration.voiceEnabled = true;
            if (argument + 1 < argc && std::string(argv[argument + 1]).rfind("--", 0) != 0) {
                configuration.voiceCapture = argv[++argument];
            }
            if (argument + 1 < argc && std::string(argv[argument + 1]).rfind("--", 0) != 0) {
                configuration.voicePlayback = argv[++argument];
            }
        } else if (option == "--video") {
            configuration.videoEnabled = true;
            if (argument + 1 < argc && std::string(argv[argument + 1]).rfind("--", 0) != 0) {
                configuration.videoDevice = argv[++argument];
            }
        } else if (option == "--screen-share") {
            configuration.screenShareEnabled = true;
        }
    }

    if (configuration.videoEnabled && configuration.screenShareEnabled) {
        error << "Choose either --video or --screen-share, not both\n";
        return std::nullopt;
    }

    return configuration;
}
}
