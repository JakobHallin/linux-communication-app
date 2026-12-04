#pragma once
#include "tcp_test_support.h"
#include "network/text_client.h"

namespace test {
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
