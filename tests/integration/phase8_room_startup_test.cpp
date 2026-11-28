#include "../support/tcp_test_support.h"

#include <spawn.h>
#include <sys/wait.h>
#include <vector>

extern char** environ;

namespace {
    struct Result { int status; std::string output; };

    Result launch(const std::string& executable, std::uint16_t port,
                  const std::vector<std::string>& options) {
        int input[2];
        int output[2];
        test::require(pipe(input) == 0 && pipe(output) == 0, "Create CLI pipes");
        test::ClientSocket inputRead(input[0]), inputWrite(input[1]);
        test::ClientSocket outputRead(output[0]), outputWrite(output[1]);
        const std::string quit = "/quit\n";
        test::require(write(inputWrite.get(), quit.data(), quit.size()) ==
                      static_cast<ssize_t>(quit.size()), "Prepare CLI input");
        inputWrite.reset();

        std::vector<std::string> arguments{executable, "127.0.0.1", std::to_string(port), "Cli"};
        arguments.insert(arguments.end(), options.begin(), options.end());
        std::vector<char*> argv;
        for (auto& argument : arguments) argv.push_back(argument.data());
        argv.push_back(nullptr);
        posix_spawn_file_actions_t actions;
        test::require(posix_spawn_file_actions_init(&actions) == 0, "Initialize spawn actions");
        posix_spawn_file_actions_adddup2(&actions, inputRead.get(), STDIN_FILENO);
        posix_spawn_file_actions_adddup2(&actions, outputWrite.get(), STDOUT_FILENO);
        posix_spawn_file_actions_adddup2(&actions, outputWrite.get(), STDERR_FILENO);
        posix_spawn_file_actions_addclose(&actions, inputRead.get());
        posix_spawn_file_actions_addclose(&actions, outputRead.get());
        posix_spawn_file_actions_addclose(&actions, outputWrite.get());
        pid_t child = -1;
        const int spawned = posix_spawn(&child, executable.c_str(), &actions, nullptr,
                                        argv.data(), environ);
        posix_spawn_file_actions_destroy(&actions);
        test::require(spawned == 0, "Start CLI");
        inputRead.reset();
        outputWrite.reset();
        std::string captured;
        char buffer[1024];
        while (true) {
            const auto count = read(outputRead.get(), buffer, sizeof(buffer));
            if (count < 0 && errno == EINTR) continue;
            if (count <= 0) break;
            captured.append(buffer, count);
        }
        int status = 0;
        pid_t waited;
        do { waited = waitpid(child, &status, 0); } while (waited < 0 && errno == EINTR);
        test::require(waited == child && WIFEXITED(status), "CLI exits normally");
        return {WEXITSTATUS(status), captured};
    }
}

int main(int argc, char** argv) {
    return test::run("Phase 8 client startup room", [&] {
        test::require(argc == 2, "Client executable argument");
        test::RunningServer fixture;
        test::require(test::waitFor([&] { return fixture.server.port() != 0; }), "Server startup");
        test::ClientSocket creator(test::connectClient(fixture.server.port()));
        test::require(test::sendAll(creator.get(), "NAME Creator\nROOM_CREATE gaming\n"), "Create room");
        test::expectLine(creator.get(), "WELCOME Creator", "Creator handshake");
        test::expectLine(creator.get(), "ROOM_CREATED 2 gaming", "Create gaming");

        const auto joined = launch(argv[1], fixture.server.port(), {"--room", "2"});
        test::require(joined.status == 0 && joined.output.find("ROOM_JOINED 2 gaming") != std::string::npos,
                      "CLI must acknowledge requested startup room: " + joined.output);
        const auto missing = launch(argv[1], fixture.server.port(), {"--room", "999"});
        test::require(missing.status != 0 && missing.output.find("ROOM_ERROR NOT_FOUND") != std::string::npos,
                      "Missing startup room must fail, not fall back to general");
        for (const auto& invalid : std::vector<std::vector<std::string>>{
                 {"--room"}, {"--room", "0"}, {"--room", "-1"}, {"--room", "4294967296"}}) {
            const auto result = launch(argv[1], fixture.server.port(), invalid);
            test::require(result.status != 0 && result.output.find("Usage: --room") != std::string::npos,
                          "Reject malformed startup room option");
        }
        const auto general = launch(argv[1], fixture.server.port(), {});
        test::require(general.status == 0 && general.output.find("Connected to general") != std::string::npos,
                      "Default startup remains general");
    });
}
