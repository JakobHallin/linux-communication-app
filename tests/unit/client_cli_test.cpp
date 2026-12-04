#include "ui/cli/terminal_ui.h"
#include "../support/check.h"

#include <sstream>
#include <vector>

namespace {
    std::optional<client::ClientConfiguration> arguments(std::vector<std::string> values,
                                                        std::ostream& error) {
        std::vector<char*> argv;
        for (auto& value : values) argv.push_back(value.data());
        return client::parseArguments(static_cast<int>(argv.size()), argv.data(), error);
    }
}

int main() {
    std::ostringstream error;
    const auto defaults = arguments({"client"}, error);
    TEST_CHECK(defaults && defaults->host == "127.0.0.1" && defaults->port == 8080);
    TEST_CHECK(defaults->name == "Client" && !defaults->voiceEnabled && !defaults->initialRoom);
    const auto configured = arguments({"client", "127.0.0.2", "9000", "Alice",
        "--voice", "none", "speaker", "--room", "2", "--video", "/dev/video1"}, error);
    TEST_CHECK(configured && configured->voiceCapture == "none" && configured->voicePlayback == "speaker");
    TEST_CHECK(configured->initialRoom == 2 && configured->videoDevice == "/dev/video1");
    TEST_CHECK(!arguments({"client", "localhost", "8080", "Alice", "--room"}, error));
    TEST_CHECK(error.str() == "Usage: --room ID (a positive room number from /rooms)\n");
    error.str("");
    TEST_CHECK(!arguments({"client", "localhost", "8080", "Alice", "--video", "--screen-share"}, error));
    TEST_CHECK(error.str() == "Choose either --video or --screen-share, not both\n");
    error.str("");
    TEST_CHECK(arguments({"client", "localhost", "8080", "Alice", "--unknown"}, error));
    const auto join = client::parseInput("/join 12", false, error);
    TEST_CHECK(join && join->type == client::ClientAction::Type::Join && join->room == 12);
    TEST_CHECK(!client::parseInput("/join 0", false, error));
    TEST_CHECK(client::parseInput("/mute", false, error)->type == client::ClientAction::Type::Message);
    TEST_CHECK(client::parseInput("/mute", true, error)->type == client::ClientAction::Type::Mute);
    TEST_CHECK(client::parseInput("/create room_a", false, error)->text == "room_a");
    TEST_CHECK(!client::parseInput("/create bad name", false, error));
    TEST_CHECK(client::parseInput("hello", false, error)->text == "hello");
}
