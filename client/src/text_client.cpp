#include "text_client.h"
#include "room_protocol.h"

#include <arpa/inet.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <string>
#include <sstream>
#include <cerrno>
#include <chrono>
#include <utility>

namespace client {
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
        if (!sendVoicePort(voicePort)) return std::nullopt;
        const auto response = receiveLine(timeoutMilliseconds);
        if (!response.has_value()) return std::nullopt;

        std::istringstream stream(*response);
        std::string command;
        unsigned int session = 0;
        unsigned int sender = 0;
        unsigned int mediaPort = 0;
        if (!(stream >> command >> session >> sender >> mediaPort) ||
            command != "VOICE_READY" || session > UINT32_MAX ||
            sender > UINT32_MAX || mediaPort == 0 || mediaPort > UINT16_MAX) {
            return std::nullopt;
        }
        return VoiceReady{static_cast<std::uint32_t>(session),
                          static_cast<std::uint32_t>(sender),
                          static_cast<std::uint16_t>(mediaPort)};
    }

    bool TextClient::sendVideoPort(std::uint16_t videoPort) {
        if (videoPort == 0) return false;
        return sendLine("VIDEO_PORT " + std::to_string(videoPort));
    }

    std::optional<VideoReady> TextClient::registerVideo(
        std::uint16_t videoPort, int timeoutMilliseconds) {
        if (!sendVideoPort(videoPort)) return std::nullopt;
        const auto response = receiveLine(timeoutMilliseconds);
        if (!response.has_value()) return std::nullopt;

        std::istringstream stream(*response);
        std::string command;
        unsigned int session = 0;
        unsigned int sender = 0;
        unsigned int mediaPort = 0;
        if (!(stream >> command >> session >> sender >> mediaPort) ||
            command != "VIDEO_READY" || session > UINT32_MAX ||
            sender > UINT32_MAX || mediaPort == 0 || mediaPort > UINT16_MAX) {
            return std::nullopt;
        }
        return VideoReady{static_cast<std::uint32_t>(session),
                          static_cast<std::uint32_t>(sender),
                          static_cast<std::uint16_t>(mediaPort)};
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
        if (socketFd >= 0) {
            shutdown(socketFd, SHUT_RDWR);
            ::close(socketFd);
            socketFd = -1;
        }
    }
}
