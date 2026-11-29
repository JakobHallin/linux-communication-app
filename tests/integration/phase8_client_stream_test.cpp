#include "../support/tcp_test_support.h"
#include "text_client.h"

namespace {
    struct Listener {
        test::ClientSocket socket{::socket(AF_INET, SOCK_STREAM, 0)};
        std::uint16_t port = 0;
        Listener() {
            test::require(socket.get() >= 0, "Create listener");
            sockaddr_in address{};
            address.sin_family = AF_INET;
            address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
            test::require(bind(socket.get(), reinterpret_cast<sockaddr*>(&address), sizeof(address)) == 0 &&
                          listen(socket.get(), 2) == 0, "Bind listener");
            socklen_t size = sizeof(address);
            test::require(getsockname(socket.get(), reinterpret_cast<sockaddr*>(&address), &size) == 0,
                          "Get listener port");
            port = ntohs(address.sin_port);
        }
        int acceptClient() {
            pollfd descriptor{socket.get(), POLLIN, 0};
            test::require(poll(&descriptor, 1, 1000) > 0, "Pending client connection");
            const int accepted = accept(socket.get(), nullptr, nullptr);
            test::require(accepted >= 0, "Accept client");
            return accepted;
        }
    };
}

int main(int argc, char**) {
    return test::run("Phase 8 client stream reception", [&] {
        Listener listener;
        client::TextClient client("127.0.0.1", listener.port);
        test::require(client.connectToServer(), "Connect client");
        test::ClientSocket peer(listener.acceptClient());
        if (argc > 1) {
            // A slow stream must not restart the timeout after every byte.
            std::jthread writer([&](std::stop_token stop) {
                for (int n = 0; n < 50 && !stop.stop_requested(); ++n) {
                    if (!test::sendAll(peer.get(), "x")) return;
                    std::this_thread::sleep_for(std::chrono::milliseconds(10));
                }
            });
            const auto start = test::Clock::now();
            test::require(!client.receiveLine(50), "Incomplete trickle has no frame");
            const auto elapsed = test::Clock::now() - start;
            writer.request_stop();
            test::require(elapsed < std::chrono::milliseconds(250), "Timeout applies to whole receive call");
            return;
        }
        test::require(test::sendAll(peer.get(), "ROOM_JOI"), "Send partial control frame");
        test::require(!client.receiveLine(20), "Incomplete frame times out");
        test::require(!client.receiveLine(-1), "Negative timeout does not consume buffered data");
        test::require(test::sendAll(peer.get(), "NED 2 gaming\r\nFROM Bob hello\n\n"), "Finish frame and coalesce two more");
        test::require(client.receiveLine(1000) == "ROOM_JOINED 2 gaming", "Preserve prefix across timeout");
        test::require(client.receiveLine(0) == "FROM Bob hello", "Nonblocking read drains available frame");
        test::require(client.receiveLine(0) == "", "Empty line is a complete frame");
        test::require(!client.receiveLine(0), "Nonblocking read without data");
        test::require(test::sendAll(peer.get(), "stale prefix"), "Send incomplete old-connection data");
        test::require(!client.receiveLine(20), "Buffer old connection prefix");
        client.close();
        test::require(client.connectToServer(), "Reconnect client");
        test::ClientSocket replacement(listener.acceptClient());
        test::require(test::sendAll(replacement.get(), "WELCOME Alice\n"), "New connection response");
        test::require(client.receiveLine(1000) == "WELCOME Alice", "Close clears incomplete frames");
        test::require(test::sendAll(replacement.get(), "unfinished"), "Send truncated EOF frame");
        replacement.reset();
        test::require(!client.receiveLine(1000), "EOF must not emit incomplete frame");
    });
}
