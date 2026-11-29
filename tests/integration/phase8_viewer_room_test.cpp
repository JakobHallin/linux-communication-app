#include "../support/client_listener.h"

#include <csignal>
#include <spawn.h>
#include <sys/wait.h>
#include <vector>

extern char** environ;

namespace {
    class Viewer {
    public:
        Viewer(const std::string& executable, std::uint16_t port) {
            std::vector<std::string> args{executable, "127.0.0.1", std::to_string(port),
                                         "Viewer", "1", "--room", "2"};
            std::vector<char*> argv;
            for (auto& arg : args) argv.push_back(arg.data());
            argv.push_back(nullptr);
            test::require(posix_spawn(&pid_, executable.c_str(), nullptr, nullptr,
                                      argv.data(), environ) == 0, "Launch viewer");
        }
        ~Viewer() {
            if (pid_ > 0) {
                kill(pid_, SIGKILL);
                while (waitpid(pid_, nullptr, 0) < 0 && errno == EINTR) {}
            }
        }
        void expectExit(int code) {
            int status = 0;
            test::require(test::waitFor([&] {
                if (waitpid(pid_, &status, WNOHANG) == pid_) { pid_ = -1; return true; }
                return false;
            }, std::chrono::seconds(4)), "Viewer terminates");
            test::require(WIFEXITED(status) && WEXITSTATUS(status) == code, "Viewer exit status");
        }
    private:
        pid_t pid_ = -1;
    };
}

int main(int argc, char** argv) {
    return test::run("Phase 8 viewer room selection", [&] {
        test::require(argc == 2, "Viewer executable argument");
        test::Listener listener;
        for (const bool exists : {true, false}) {
            Viewer viewer(argv[1], listener.port);
            test::ClientSocket peer(listener.acceptClient());
            test::expectLine(peer.get(), "NAME Viewer", "Viewer handshake");
            test::require(test::sendAll(peer.get(), "WELCOME Viewer\n"), "Welcome viewer");
            test::expectLine(peer.get(), "ROOM_JOIN 2", "Select room before video registration");
            if (!exists) {
                test::require(test::sendAll(peer.get(), "ROOM_ERROR NOT_FOUND\n"), "Reject room");
                viewer.expectExit(1);
                continue;
            }
            test::require(test::sendAll(peer.get(), "FROM Bob hello\nROOM_JOINED 2 gaming\n"), "Acknowledge room after chat");
            std::string registration;
            test::require(test::receiveLine(peer.get(), registration) && registration.starts_with("VIDEO_PORT "),
                          "Video registration follows successful join");
            test::require(test::sendAll(peer.get(), "VIDEO_READY 2 1 12345\n"), "Video ready");
            viewer.expectExit(0);
        }
    });
}
