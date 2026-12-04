#pragma once

#include <cstdint>
#include <charconv>
#include <optional>
#include <string>
#include <string_view>

namespace room {
    enum class CommandType { List, Create, Join, Leave, Participants, Watch, Unwatch };

    struct Command {
        CommandType type;
        std::string name;
        std::uint32_t id = 0;
    };

    // Complete frames without a trailing newline. Invalid commands are rejected.
    inline std::optional<Command> parseCommand(std::string_view frame) {
        if (frame == "ROOMS") return Command{CommandType::List, {}};
        if (frame == "ROOM_WATCH") return Command{CommandType::Watch, {}};
        if (frame == "ROOM_UNWATCH") return Command{CommandType::Unwatch, {}};
        if (frame == "ROOM_LEAVE") return Command{CommandType::Leave, {}};
        if (frame == "ROOM_PARTICIPANTS") return Command{CommandType::Participants, {}};
        constexpr std::string_view createPrefix = "ROOM_CREATE ";
        if (frame.starts_with(createPrefix)) {
            const auto name = frame.substr(createPrefix.size());
            if (name.empty() || name.size() > 32) return std::nullopt;
            for (const unsigned char c : name) {
                if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                      (c >= '0' && c <= '9') || c == '_' || c == '-')) {
                    return std::nullopt;
                }
            }
            return Command{CommandType::Create, std::string(name)};
        }
        constexpr std::string_view joinPrefix = "ROOM_JOIN ";
        if (frame.starts_with(joinPrefix)) {
            const auto digits = frame.substr(joinPrefix.size());
            std::uint32_t id = 0;
            const auto parsed = std::from_chars(digits.data(), digits.data() + digits.size(), id);
            if (parsed.ec == std::errc{} && parsed.ptr == digits.data() + digits.size() && id != 0) {
                return Command{CommandType::Join, {}, id};
            }
        }
        return std::nullopt;
    }
}
