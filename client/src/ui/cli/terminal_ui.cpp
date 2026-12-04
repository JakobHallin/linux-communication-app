#include "ui/cli/terminal_ui.h"
#include "protocol/room_protocol.h"

#include <iostream>

namespace client {
    TerminalUi::TerminalUi(std::istream& input, std::ostream& output, std::ostream& error)
        : input(input), output(output), error(error) {}

    ClientEvents TerminalUi::events() {
        return {[this](const std::string& text) { output << text; },
                [this](const std::string& text) { error << text; }};
    }

    void TerminalUi::run(ClientApplication& application, bool voiceEnabled) {
        std::string line;
        while (std::getline(input, line) && line != "/quit") {
            const auto action = parseInput(line, voiceEnabled, error);
            if (action && !application.execute(*action)) break;
        }
    }
}
