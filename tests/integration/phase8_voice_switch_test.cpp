#include "../support/tcp_test_support.h"

#include <csignal>
#include <fcntl.h>
#include <spawn.h>
#include <sys/wait.h>
#include <vector>

extern char** environ;

namespace {
    class ClientProcess {
    public:
        ClientProcess(const std::string& executable, std::uint16_t port) {
            int input[2];
            test::require(pipe2(input, O_CLOEXEC) == 0, "Create client input");
            test::ClientSocket readEnd(input[0]);
            input_ = input[1];
            std::vector<std::string> arguments{executable, "127.0.0.1", std::to_string(port),
                                               "Alice", "--voice", "none", "none"};
            std::vector<char*> argv;
            for (auto& argument : arguments) argv.push_back(argument.data());
            argv.push_back(nullptr);
            posix_spawn_file_actions_t actions;
            test::require(posix_spawn_file_actions_init(&actions) == 0, "Initialize spawn");
            posix_spawn_file_actions_adddup2(&actions, readEnd.get(), STDIN_FILENO);
            const int result = posix_spawn(&pid_, executable.c_str(), &actions, nullptr,
                                           argv.data(), environ);
            posix_spawn_file_actions_destroy(&actions);
            if (result != 0) {
                close(input_);
                input_ = -1;
                test::require(false, "Start voice-enabled client");
            }
        }
        ~ClientProcess() {
            if (input_ >= 0) close(input_);
            if (pid_ > 0) {
                kill(pid_, SIGKILL);
                while (waitpid(pid_, nullptr, 0) < 0 && errno == EINTR) {}
            }
        }
        void command(const std::string& line) {
            const auto bytes = line + "\n";
            test::require(write(input_, bytes.data(), bytes.size()) ==
                          static_cast<ssize_t>(bytes.size()), "Send CLI command " + line);
        }
        void finish() {
            command("/quit");
            int status = 0;
            test::require(test::waitFor([&] {
                const auto result = waitpid(pid_, &status, WNOHANG);
                if (result == pid_) { pid_ = -1; return true; }
                return false;
            }, std::chrono::seconds(4)), "Client exits after switch");
            test::require(WIFEXITED(status) && WEXITSTATUS(status) == 0, "Successful client exit");
        }
    private:
        int input_ = -1;
        pid_t pid_ = -1;
    };
}

int main(int argc, char** argv) {
    signal(SIGPIPE, SIG_IGN);
    return test::run("Phase 8 voice client room switching", [&] {
        test::require(argc == 2, "Pass the voice-enabled client executable");
        test::ClientSocket listener(socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0));
        test::require(listener.get() >= 0, "Create listener");
        sockaddr_in address{};
        address.sin_family = AF_INET;
        address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        test::require(bind(listener.get(), reinterpret_cast<sockaddr*>(&address), sizeof(address)) == 0 &&
                      listen(listener.get(), 1) == 0, "Listen for client");
        socklen_t length = sizeof(address);
        test::require(getsockname(listener.get(), reinterpret_cast<sockaddr*>(&address), &length) == 0,
                      "Read listener port");
        ClientProcess client(argv[1], ntohs(address.sin_port));
        pollfd descriptor{listener.get(), POLLIN, 0};
        test::require(poll(&descriptor, 1, 2000) > 0, "Client connects");
        test::ClientSocket connection(accept4(listener.get(), nullptr, nullptr, SOCK_CLOEXEC));
        test::require(connection.get() >= 0, "Accept client");
        const auto reply = [&](const std::string& line) {
            test::require(test::sendAll(connection.get(), line + "\n"), "Reply " + line);
        };
        const auto registration = [&](unsigned room, bool interleave = true) {
            std::string line;
            test::require(test::receiveLine(connection.get(), line), "Expected voice re-registration");
            test::require(line.starts_with("VOICE_PORT "), "Expected VOICE_PORT; got " + line);
            const auto port = std::stoul(line.substr(11));
            test::require(port > 0 && port <= UINT16_MAX, "Valid voice endpoint");
            if (interleave) reply("FROM Bob hello");
            reply("VOICE_READY " + std::to_string(room) + " 1 12345");
        };
        test::expectLine(connection.get(), "NAME Alice", "Handshake");
        reply("WELCOME Alice");
        registration(1, false);
        const auto command = [&](const std::string& input, const std::string& frame,
                                 const std::string& response) {
            client.command(input);
            test::expectLine(connection.get(), frame, input);
            reply(response);
        };
        command("/join 2", "ROOM_JOIN 2", "ROOM_JOINED 2 gaming");
        registration(2);
        command("/join 2", "ROOM_JOIN 2", "ROOM_JOINED 2 gaming");
        command("/join 999", "ROOM_JOIN 999", "ROOM_ERROR NOT_FOUND");
        command("/leave", "ROOM_LEAVE", "ROOM_LEFT");
        command("/join 1", "ROOM_JOIN 1", "ROOM_JOINED 1 general");
        registration(1);
        client.finish();
    });
}
