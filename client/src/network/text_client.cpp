#include "network/text_client.h"
#include "protocol/room_protocol.h"

#include <arpa/inet.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <string>
#include <charconv>
#include <cerrno>
#include <chrono>
#include <utility>

namespace client {
    std::optional<VoiceReady> parseMediaReady(std::string_view frame,
                                             std::string_view expectedCommand) {
        if (!frame.starts_with(expectedCommand) || frame.size() <= expectedCommand.size() ||
            frame[expectedCommand.size()] != ' ') return std::nullopt;
        frame.remove_prefix(expectedCommand.size() + 1);
        std::uint32_t fields[3]{};
        for (unsigned index = 0; index < 3; ++index) {
            const auto separator = frame.find(' ');
            if ((index < 2) != (separator != std::string_view::npos)) return std::nullopt;
            const auto token = frame.substr(0, separator);
            const auto parsed = std::from_chars(token.data(), token.data() + token.size(), fields[index]);
            if (parsed.ec != std::errc{} || parsed.ptr != token.data() + token.size() || fields[index] == 0)
                return std::nullopt;
            if (index < 2) frame.remove_prefix(separator + 1);
        }
        if (fields[2] > UINT16_MAX) return std::nullopt;
        return VoiceReady{fields[0], fields[1], static_cast<std::uint16_t>(fields[2])};
    }

    TextClient::TextClient(std::string serverHost, std::uint16_t serverPort)
        : host(std::move(serverHost)), port(serverPort) {}

    TextClient::~TextClient() { close(); }

    bool TextClient::connectToServer() {
        if (socketFd >= 0) return true;
        socketFd = socket(AF_INET, SOCK_STREAM, 0);
        if (socketFd < 0) return false;

        sockaddr_in address{};
        address.sin_family = AF_INET;
        address.sin_port = htons(port);
        if (inet_pton(AF_INET, host.c_str(), &address.sin_addr) != 1 ||
            connect(socketFd, reinterpret_cast<sockaddr*>(&address), sizeof(address)) < 0) {
            close();
            return false;
        }
        return true;
    }

    bool TextClient::sendName(const std::string& name) {
        return sendLine("NAME " + name);
    }

    bool TextClient::sendVoicePort(std::uint16_t voicePort) {
        if (voicePort == 0) return false;
        return sendLine("VOICE_PORT " + std::to_string(voicePort));
    }

    std::optional<VoiceReady> TextClient::registerVoice(
        std::uint16_t voicePort, int timeoutMilliseconds) {
        if (timeoutMilliseconds < 0 || !sendVoicePort(voicePort)) return std::nullopt;
        return awaitMediaReady("VOICE_READY", timeoutMilliseconds);
    }

    bool TextClient::sendVideoPort(std::uint16_t videoPort) {
        if (videoPort == 0) return false;
        return sendLine("VIDEO_PORT " + std::to_string(videoPort));
    }

    std::optional<VideoReady> TextClient::registerVideo(
        std::uint16_t videoPort, int timeoutMilliseconds) {
        if (timeoutMilliseconds < 0 || !sendVideoPort(videoPort)) return std::nullopt;
        const auto ready = awaitMediaReady("VIDEO_READY", timeoutMilliseconds);
        if (!ready) return std::nullopt;
        return VideoReady{ready->sessionId, ready->senderId, ready->mediaPort};
    }

    bool TextClient::sendMessage(const std::string& message) {
        return sendLine("MSG " + message);
    }

    bool TextClient::listRooms() { return sendLine("ROOMS"); }

    bool TextClient::createRoom(const std::string& name) {
        const std::string command = "ROOM_CREATE " + name;
        return room::parseCommand(command).has_value() && sendLine(command);
    }

    bool TextClient::joinRoom(std::uint32_t roomId) {
        return roomId != 0 && sendLine("ROOM_JOIN " + std::to_string(roomId));
    }

    bool TextClient::leaveRoom() { return sendLine("ROOM_LEAVE"); }
    bool TextClient::listParticipants() { return sendLine("ROOM_PARTICIPANTS"); }
    bool TextClient::watchRoom(bool enabled) {
        return sendLine(enabled ? "ROOM_WATCH" : "ROOM_UNWATCH");
    }

    bool TextClient::sendLine(const std::string& line) {
        if (socketFd < 0) return false;
        const std::string framed = line + "\n";
        std::size_t sent = 0;
        while (sent < framed.size()) {
            const auto result = send(socketFd, framed.data() + sent,
                                     framed.size() - sent, MSG_NOSIGNAL);
            if (result <= 0) return false;
            sent += static_cast<std::size_t>(result);
        }
        return true;
    }

    std::optional<std::string> TextClient::receiveLine(int timeoutMilliseconds) {
        if (socketFd < 0 || timeoutMilliseconds < 0) return std::nullopt;
        if (!deferredLines.empty()) {
            auto line = std::move(deferredLines.front());
            deferredLines.pop_front();
            return line;
        }
        return receiveSocketLine(timeoutMilliseconds);
    }

    std::optional<VoiceReady> TextClient::awaitMediaReady(std::string_view command,
                                                        int timeoutMilliseconds) {
        const auto deadline = std::chrono::steady_clock::now() +
                              std::chrono::milliseconds(timeoutMilliseconds);
        while (true) {
            int remaining = 0;
            if (timeoutMilliseconds > 0) {
                const auto now = std::chrono::steady_clock::now();
                if (now >= deadline) return std::nullopt;
                remaining = static_cast<int>(std::chrono::ceil<std::chrono::milliseconds>(deadline - now).count());
            }
            // Do not re-read deferred events while waiting for a control reply.
            auto response = receiveSocketLine(remaining);
            if (!response) return std::nullopt;
            if (response->starts_with("FROM ") || response->starts_with("ROOM_EVENT ")) {
                deferredLines.push_back(std::move(*response));
                continue;
            }
            return parseMediaReady(*response, command);
        }
    }

    std::optional<std::string> TextClient::receiveSocketLine(int timeoutMilliseconds) {
        if (socketFd < 0 || timeoutMilliseconds < 0) return std::nullopt;
        const auto deadline = std::chrono::steady_clock::now() +
                              std::chrono::milliseconds(timeoutMilliseconds);
        while (true) {
            int remaining = 0;
            if (timeoutMilliseconds > 0) {
                const auto now = std::chrono::steady_clock::now();
                if (now >= deadline) return std::nullopt;
                remaining = static_cast<int>(std::chrono::ceil<std::chrono::milliseconds>(
                    deadline - now).count());
            }
            pollfd descriptor{socketFd, POLLIN, 0};
            const int ready = poll(&descriptor, 1, remaining);
            if (ready < 0 && errno == EINTR) continue;
            if (ready <= 0) return std::nullopt;
            char character = 0;
            const auto received = recv(socketFd, &character, 1, MSG_DONTWAIT);
            if (received < 0 && (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK)) continue;
            if (received <= 0) {
                partialLine.clear();
                return std::nullopt;
            }
            if (character == '\n') return std::exchange(partialLine, {});
            if (character != '\r') partialLine.push_back(character);
        }
    }

    void TextClient::close() {
        partialLine.clear();
        deferredLines.clear();
        if (socketFd >= 0) {
            shutdown(socketFd, SHUT_RDWR);
            ::close(socketFd);
            socketFd = -1;
        }
    }
}
