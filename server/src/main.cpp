#include <iostream>
#include "network/tcp_server.h"

int main() {
    std::cout << "starting program" << std::endl;
    server::TcpServer server(8080, true);
    int result = server.start();

    if (result != 0) {
        std::cerr << "Failed to start TCP server\n";
        return 1;
    }
    return 0;
}
