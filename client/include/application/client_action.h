#pragma once

#include <cstdint>
#include <string>

namespace client {
    struct ClientAction {
        enum class Type { Message, Rooms, Create, Join, Leave, Participants, Watch, Unwatch, Mute };
        Type type;
        std::string text;
        std::uint32_t room = 0;
    };
}
