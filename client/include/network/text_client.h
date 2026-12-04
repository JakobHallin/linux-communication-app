#ifndef INCLUDE_TEXT_CLIENT_H
#define INCLUDE_TEXT_CLIENT_H

#include <cstdint>
#include <deque>
#include <optional>
#include <string>
#include <string_view>

namespace client {
    struct VoiceReady {
        std::uint32_t sessionId;
        std::uint32_t senderId;
        std::uint16_t mediaPort;
    };

    struct VideoReady {
        std::uint32_t sessionId;
        std::uint32_t senderId;
        std::uint16_t mediaPort;
    };

    std::optional<VoiceReady> parseMediaReady(std::string_view frame,
                                             std::string_view expectedCommand);

    class TextClient {
    public:
        TextClient(std::string host, std::uint16_t port);
        ~TextClient();
        TextClient(const TextClient&) = delete;
        TextClient& operator=(const TextClient&) = delete;

        bool connectToServer();
        bool sendName(const std::string& name);
        bool sendVoicePort(std::uint16_t port);
        // Registration owns the receive stream until completion. Interleaved
        // chat/events are retained for subsequent receiveLine calls.
        std::optional<VoiceReady> registerVoice(std::uint16_t port,
                                                int timeoutMilliseconds);
        bool sendVideoPort(std::uint16_t port);
        std::optional<VideoReady> registerVideo(std::uint16_t port,
                                                int timeoutMilliseconds);
        bool sendMessage(const std::string& message);
        bool listRooms();
        bool createRoom(const std::string& name);
        bool joinRoom(std::uint32_t roomId);
        bool leaveRoom();
        bool listParticipants();
        bool watchRoom(bool enabled);
        // One deadline per call; incomplete frames survive a timeout. Zero
        // polls available data, negative values leave the stream untouched.
        // Call from a single receiving thread.
        std::optional<std::string> receiveLine(int timeoutMilliseconds);
        void close();

    private:
        bool sendLine(const std::string& line);
        std::optional<std::string> receiveSocketLine(int timeoutMilliseconds);
        std::optional<VoiceReady> awaitMediaReady(std::string_view command, int timeoutMilliseconds);

        std::string host;
        std::uint16_t port;
        int socketFd = -1;
        std::string partialLine;
        std::deque<std::string> deferredLines;
    };
}

#endif // INCLUDE_TEXT_CLIENT_H
