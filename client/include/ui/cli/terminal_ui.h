#pragma once

#include "application/client_application.h"

#include <iosfwd>
#include <optional>

namespace client {
    std::optional<ClientConfiguration> parseArguments(int argc, char** argv, std::ostream& error);
    std::optional<ClientAction> parseInput(const std::string& line, bool voiceEnabled,
                                         std::ostream& error);

    class TerminalUi {
    public:
        TerminalUi(std::istream& input, std::ostream& output, std::ostream& error);
        ClientEvents events();
        void run(ClientApplication& application, bool voiceEnabled);
    private:
        std::istream& input;
        std::ostream& output;
        std::ostream& error;
    };
}
