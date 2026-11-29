#include "text_client.h"
#include "room_protocol.h"
#include "video_client.h"
#ifdef ENABLE_WAYLAND_SCREEN_CAPTURE
#include "screen_video_client.h"
#endif
#ifdef ENABLE_LIVE_AUDIO_CLIENT
#include "voice_client.h"
#endif

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <iostream>
#include <memory>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>

int main(int argc, char** argv) {
    const std::string host = argc > 1 ? argv[1] : "127.0.0.1";
    const auto port = argc > 2 ? static_cast<std::uint16_t>(std::stoul(argv[2])) : 8080;
    const std::string name = argc > 3 ? argv[3] : "Client";
    bool voiceEnabled = false;
    bool videoEnabled = false;
    bool screenShareEnabled = false;
    std::optional<std::uint32_t> initialRoom;
    std::string voiceCapture = "default";
    std::string voicePlayback = "default";
    std::string videoDevice = "/dev/video0";
    for (int argument = 4; argument < argc; ++argument) {
        const std::string option = argv[argument];
        if (option == "--room") {
            const auto command = room::parseCommand("ROOM_JOIN " +
                (argument + 1 < argc ? std::string(argv[++argument]) : std::string{}));
            if (!command) {
                std::cerr << "Usage: --room ID (a positive room number from /rooms)\n";
                return 1;
            }
            initialRoom = command->id;
        } else if (option == "--voice") {
            voiceEnabled = true;
            if (argument + 1 < argc && std::string(argv[argument + 1]).rfind("--", 0) != 0) {
                voiceCapture = argv[++argument];
            }
            if (argument + 1 < argc && std::string(argv[argument + 1]).rfind("--", 0) != 0) {
                voicePlayback = argv[++argument];
            }
        } else if (option == "--video") {
            videoEnabled = true;
            if (argument + 1 < argc && std::string(argv[argument + 1]).rfind("--", 0) != 0) {
                videoDevice = argv[++argument];
            }
        } else if (option == "--screen-share") {
            screenShareEnabled = true;
        }
    }

    if (videoEnabled && screenShareEnabled) {
        std::cerr << "Choose either --video or --screen-share, not both\n";
        return 1;
    }

    client::TextClient textClient(host, port);
    if (!textClient.connectToServer()) {
        std::cerr << "Failed to connect to " << host << ':' << port << '\n';
        return 1;
    }
    if (!textClient.sendName(name)) {
        std::cerr << "Failed to send display name\n";
        textClient.close();
        return 1;
    }
    const auto welcome = textClient.receiveLine(1000);
    if (!welcome.has_value()) {
        std::cerr << "Server did not acknowledge the display name\n";
        textClient.close();
        return 1;
    }

    std::cout << *welcome << '\n';
    if (initialRoom) {
        if (!textClient.joinRoom(*initialRoom)) {
            std::cerr << "Failed to request startup room\n";
            return 1;
        }
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
        const std::string acknowledgement = "ROOM_JOINED " + std::to_string(*initialRoom) + " ";
        bool joined = false;
        while (std::chrono::steady_clock::now() < deadline) {
            const auto response = textClient.receiveLine(250);
            if (!response) continue;
            std::cout << *response << '\n';
            if (response->starts_with(acknowledgement)) {
                joined = true;
                break;
            }
            if (response->starts_with("ROOM_ERROR ")) break;
        }
        if (!joined) {
            std::cerr << "Failed to join startup room\n";
            return 1;
        }
    } else {
        std::cout << "Connected to general.\n";
    }
    std::cout << "Type messages; use /quit to disconnect.\n"
              << "Rooms: /rooms, /create NAME, /join ID, /leave, /who, /watch, /unwatch.\n";
#ifdef ENABLE_LIVE_AUDIO_CLIENT
    std::unique_ptr<client::VoiceClient> voice;
    if (voiceEnabled) {
        voice = std::make_unique<client::VoiceClient>(
            host, 0, 0, 0, voiceCapture, voicePlayback);
        if (!voice->start()) {
            std::cerr << "Failed to start voice UDP socket\n";
            textClient.close();
            return 1;
        }
        const auto ready = textClient.registerVoice(voice->localPort(), 1000);
        if (!ready.has_value()) {
            std::cerr << "Server did not acknowledge voice registration\n";
            voice->stop();
            textClient.close();
            return 1;
        }
        voice->setMediaPort(ready->mediaPort);
        voice->setIdentity(ready->sessionId, ready->senderId);
        voice->activate();
        std::cout << "Voice enabled (session " << ready->sessionId
                  << ", sender " << ready->senderId << ")\n";
    }
#else
    if (voiceEnabled) {
        std::cerr << "Voice support is disabled; rebuild with ENABLE_LIVE_AUDIO_CLIENT=ON\n";
        textClient.close();
        return 1;
    }
#endif
    std::unique_ptr<client::VideoClient> video;
    if (videoEnabled) {
        video = std::make_unique<client::VideoClient>(host, videoDevice);
        if (!video->start()) {
            std::cerr << "Failed to start video UDP socket\n";
            textClient.close();
            return 1;
        }
        const auto ready = textClient.registerVideo(video->localPort(), 1000);
        if (!ready.has_value()) {
            std::cerr << "Server did not acknowledge video registration\n";
            video->stop();
            textClient.close();
            return 1;
        }
        video->setMediaPort(ready->mediaPort);
        video->setIdentity(ready->sessionId, ready->senderId);
        if (!video->activate()) {
            std::cerr << "Failed to start webcam capture: " << videoDevice << '\n';
            video->stop();
            textClient.close();
            return 1;
        }
        std::cout << "Video enabled (session " << ready->sessionId
                  << ", sender " << ready->senderId << ")\n";
    }
#ifdef ENABLE_WAYLAND_SCREEN_CAPTURE
    std::unique_ptr<client::ScreenVideoClient> screenVideo;
    if (screenShareEnabled) {
        screenVideo = std::make_unique<client::ScreenVideoClient>(host);
        if (!screenVideo->start()) {
            std::cerr << "Failed to start screen-share UDP socket\n";
            textClient.close();
            return 1;
        }
        const auto ready = textClient.registerVideo(screenVideo->localPort(), 1000);
        if (!ready.has_value()) {
            std::cerr << "Server did not acknowledge screen-share registration\n";
            screenVideo->stop();
            textClient.close();
            return 1;
        }
        screenVideo->setMediaPort(ready->mediaPort);
        screenVideo->setIdentity(ready->sessionId, ready->senderId);
        if (!screenVideo->activate()) {
            std::cerr << "Failed to start Wayland screen capture\n";
            screenVideo->stop();
            textClient.close();
            return 1;
        }
        std::cout << "Screen sharing enabled (session " << ready->sessionId
                  << ", sender " << ready->senderId << ")\n";
    }
#else
    if (screenShareEnabled) {
        std::cerr << "Screen sharing is disabled; rebuild with "
                     "ENABLE_WAYLAND_SCREEN_CAPTURE=ON\n";
        textClient.close();
        return 1;
    }
#endif
    std::mutex mediaMutex;
    std::condition_variable transitionDone;
    bool transitionPending = false;
    auto currentRoom = initialRoom.value_or(1);
    const auto pauseMedia = [&] {
#ifdef ENABLE_LIVE_AUDIO_CLIENT
        if (voice) voice->stop();
#endif
        if (video) video->stop();
#ifdef ENABLE_WAYLAND_SCREEN_CAPTURE
        if (screenVideo) screenVideo->stop();
#endif
    };
    // Only the receiver reads control frames after startup. Hold mediaMutex
    // during transitions so commands cannot overtake re-registration.
    const auto restartMedia = [&] {
        const auto awaitReady = [&](const std::string& expected) -> std::optional<client::VoiceReady> {
            const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
            while (std::chrono::steady_clock::now() < deadline) {
                const auto response = textClient.receiveLine(250);
                if (!response) continue;
                std::cout << *response << '\n';
                if (response->starts_with("ROOM_ERROR ")) return std::nullopt;
                std::istringstream fields(*response);
                std::string command;
                std::uint32_t room = 0, sender = 0, port = 0;
                if (fields >> command >> room >> sender >> port && command == expected &&
                    room == currentRoom && sender != 0 && port > 0 && port <= UINT16_MAX) {
                    return client::VoiceReady{room, sender, static_cast<std::uint16_t>(port)};
                }
            }
            return std::nullopt;
        };
#ifdef ENABLE_LIVE_AUDIO_CLIENT
        if (voice) {
            const auto ready = voice->start() && textClient.sendVoicePort(voice->localPort())
                ? awaitReady("VOICE_READY") : std::nullopt;
            if (ready) {
                voice->setMediaPort(ready->mediaPort);
                voice->setIdentity(ready->sessionId, ready->senderId);
                voice->activate();
            } else {
                voice->stop();
                std::cerr << "Voice restart failed; switch rooms to retry.\n";
            }
        }
#endif
        const auto restartVideo = [&](auto& source) {
            if (!source) return;
            const auto ready = source->start() && textClient.sendVideoPort(source->localPort())
                ? awaitReady("VIDEO_READY") : std::nullopt;
            if (ready) {
                source->setMediaPort(ready->mediaPort);
                source->setIdentity(ready->sessionId, ready->senderId);
                if (source->activate()) return;
            }
            source->stop();
            std::cerr << "Video restart failed; switch rooms to retry.\n";
        };
        restartVideo(video);
#ifdef ENABLE_WAYLAND_SCREEN_CAPTURE
        restartVideo(screenVideo);
#endif
    };
    std::atomic_bool running{true};
    std::thread receiver([&] {
        while (running) {
            const auto line = textClient.receiveLine(250);
            if (line.has_value()) {
                std::lock_guard lock(mediaMutex);
                if (*line == "ROOM_LEFT") {
                    pauseMedia();
                    currentRoom = 0;
                } else if (line->starts_with("ROOM_JOINED ")) {
                    std::istringstream response(*line);
                    std::string command;
                    std::uint32_t destination = 0;
                    if (response >> command >> destination && destination != currentRoom) {
                        pauseMedia();
                        currentRoom = destination;
                        restartMedia();
                    }
                }
                if (*line == "ROOM_LEFT" || line->starts_with("ROOM_JOINED ") ||
                    line->starts_with("ROOM_ERROR ")) {
                    transitionPending = false;
                    transitionDone.notify_all();
                }
                std::cout << *line << '\n';
            }
        }
    });

    std::string line;
#ifdef ENABLE_LIVE_AUDIO_CLIENT
    bool voiceMuted = false;
#endif
    while (std::getline(std::cin, line) && line != "/quit") {
        std::unique_lock commandLock(mediaMutex);
        if (!transitionDone.wait_for(commandLock, std::chrono::seconds(10),
                                     [&] { return !transitionPending; })) {
            std::cerr << "Room transition timed out.\n";
            break;
        }
        bool roomCommand = true;
        bool sent = false;
        if (line == "/rooms") sent = textClient.listRooms();
        else if (line == "/watch") sent = textClient.watchRoom(true);
        else if (line == "/unwatch") sent = textClient.watchRoom(false);
        else if (line == "/leave") {
            sent = textClient.leaveRoom();
            transitionPending = sent;
        }
        else if (line == "/who") sent = textClient.listParticipants();
        else if (line == "/create" || line.starts_with("/create ")) {
            const auto command = room::parseCommand("ROOM_CREATE " +
                (line.size() > 8 ? line.substr(8) : std::string{}));
            if (!command) {
                std::cerr << "Usage: /create NAME (1-32 letters, digits, _ or -)\n";
                continue;
            }
            sent = textClient.createRoom(command->name);
        } else if (line == "/join" || line.starts_with("/join ")) {
            const auto command = room::parseCommand("ROOM_JOIN " +
                (line.size() > 6 ? line.substr(6) : std::string{}));
            if (!command) {
                std::cerr << "Usage: /join ID (a positive room number from /rooms)\n";
                continue;
            }
            sent = textClient.joinRoom(command->id);
            transitionPending = sent;
        } else roomCommand = false;
        if (roomCommand) {
            if (!sent) {
                std::cerr << "Failed to send room command\n";
                break;
            }
            continue;
        }
#ifdef ENABLE_LIVE_AUDIO_CLIENT
        if (line == "/mute" && voice) {
            voiceMuted = !voiceMuted;
            voice->setMuted(voiceMuted);
            std::cout << (voiceMuted ? "Microphone muted.\n" : "Microphone unmuted.\n");
            continue;
        }
#endif
        if (!line.empty() && !textClient.sendMessage(line)) {
            std::cerr << "Failed to send message\n";
            break;
        }
    }
    running = false;
    receiver.join();
#ifdef ENABLE_LIVE_AUDIO_CLIENT
    if (voice) voice->stop();
#endif
    if (video) video->stop();
#ifdef ENABLE_WAYLAND_SCREEN_CAPTURE
    if (screenVideo) screenVideo->stop();
#endif
    textClient.close();
    std::cout << "Disconnected.\n";
    return 0;
}
