#pragma once

#include <cstdint>
#include <optional>
#include <string>

namespace client {
    struct ClientConfiguration {
        std::string host = "127.0.0.1";
        std::uint16_t port = 8080;
        std::string name = "Client";
        bool voiceEnabled = false;
        bool videoEnabled = false;
        bool screenShareEnabled = false;
        std::optional<std::uint32_t> initialRoom;
        std::string voiceCapture = "default";
        std::string voicePlayback = "default";
        std::string videoDevice = "/dev/video0";
    };
}
