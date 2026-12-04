#pragma once

#include "server_application.h"
#include "media/media_service.h"

#include <functional>
#include <netinet/in.h>

namespace server {
    // Composition shared by the executable and existing in-process TCP tests.
    // ResolvePeer returns borrowed transport data by value, never a connection.
    struct ServerRuntime {
        using Delivery = std::function<void(ConnectionId, std::string)>;
        using ResolvePeer = std::function<sockaddr_in(ConnectionId)>;
        using Close = std::function<void(ConnectionId)>;
        ServerRuntime(Delivery deliver, ResolvePeer resolve, Close close);
        MediaService media;
        ServerApplication application;
    };
}
