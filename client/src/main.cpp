#include "application/client_application.h"
#include "ui/cli/terminal_ui.h"

#include <iostream>
#include <utility>

int main(int argc, char** argv) {
    auto configuration = client::parseArguments(argc, argv, std::cerr);
    if (!configuration) return 1;
    const bool voiceEnabled = configuration->voiceEnabled;
    client::TerminalUi terminal(std::cin, std::cout, std::cerr);
    client::ClientApplication application(std::move(*configuration), terminal.events());
    if (!application.start()) return 1;
    terminal.run(application, voiceEnabled);
    application.stop();
    return 0;
}
