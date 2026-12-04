#include "application/client_application.h"
#include "text_client.h"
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

#include <utility>
#include <vector>

namespace client {
struct ClientApplication::Impl {
    ClientConfiguration configuration;
    ClientEvents events;
    TextClient textClient;
#ifdef ENABLE_LIVE_AUDIO_CLIENT
    std::unique_ptr<VoiceClient> voice;
    bool voiceMuted = false;
#endif
    std::unique_ptr<VideoClient> video;
#ifdef ENABLE_WAYLAND_SCREEN_CAPTURE
    std::unique_ptr<ScreenVideoClient> screenVideo;
#endif
    struct Session {
        std::uint32_t currentRoom;
        bool transitionPending = false;
    } session;
    std::mutex mediaMutex;
    std::condition_variable transitionDone;
    std::atomic_bool running{false};
    std::thread receiver;
    bool started = false;
    Impl(ClientConfiguration value, ClientEvents sinks)
        : configuration(std::move(value)), events(std::move(sinks)),
          textClient(configuration.host, configuration.port),
          session{1} {}
    void write(const std::string& text) { events.output(text); }
    void fail(const std::string& text) { events.error(text); }
    bool start() {
        [[maybe_unused]] const auto& host = configuration.host;
        [[maybe_unused]] const auto& port = configuration.port;
        [[maybe_unused]] const auto& name = configuration.name;
        [[maybe_unused]] const auto& voiceEnabled = configuration.voiceEnabled;
        [[maybe_unused]] const auto& videoEnabled = configuration.videoEnabled;
        [[maybe_unused]] const auto& screenShareEnabled = configuration.screenShareEnabled;
        [[maybe_unused]] const auto& initialRoom = configuration.initialRoom;
        [[maybe_unused]] const auto& voiceCapture = configuration.voiceCapture;
        [[maybe_unused]] const auto& voicePlayback = configuration.voicePlayback;
        [[maybe_unused]] const auto& videoDevice = configuration.videoDevice;
        if (!textClient.connectToServer()) {
            { std::ostringstream text; text << "Failed to connect to " << host << ':' << port << '\n'; fail(text.str()); }
            return false;
        }
        if (!textClient.sendName(name)) {
            { std::ostringstream text; text << "Failed to send display name\n"; fail(text.str()); }
            textClient.close();
            return false;
        }
        const auto welcome = textClient.receiveLine(1000);
        if (!welcome.has_value()) {
            { std::ostringstream text; text << "Server did not acknowledge the display name\n"; fail(text.str()); }
            textClient.close();
            return false;
        }

        { std::ostringstream text; text << *welcome << '\n'; write(text.str()); }
        if (initialRoom) {
            if (!textClient.joinRoom(*initialRoom)) {
                { std::ostringstream text; text << "Failed to request startup room\n"; fail(text.str()); }
                return false;
            }
            const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
            const std::string acknowledgement = "ROOM_JOINED " + std::to_string(*initialRoom) + " ";
            bool joined = false;
            while (std::chrono::steady_clock::now() < deadline) {
                const auto response = textClient.receiveLine(250);
                if (!response) continue;
                { std::ostringstream text; text << *response << '\n'; write(text.str()); }
                if (response->starts_with(acknowledgement)) {
                    joined = true;
                    break;
                }
                if (response->starts_with("ROOM_ERROR ")) break;
            }
            if (!joined) {
                { std::ostringstream text; text << "Failed to join startup room\n"; fail(text.str()); }
                return false;
            }
            session.currentRoom = *initialRoom;
        } else {
            { std::ostringstream text; text << "Connected to general.\n"; write(text.str()); }
        }
        { std::ostringstream text; text << "Type messages; use /quit to disconnect.\n"
                  << "Rooms: /rooms, /create NAME, /join ID, /leave, /who, /watch, /unwatch.\n"; write(text.str()); }
#ifdef ENABLE_LIVE_AUDIO_CLIENT
        if (voiceEnabled) {
            voice = std::make_unique<client::VoiceClient>(
                host, 0, 0, 0, voiceCapture, voicePlayback);
            if (!voice->start()) {
                { std::ostringstream text; text << "Failed to start voice UDP socket\n"; fail(text.str()); }
                textClient.close();
                return false;
            }
            const auto ready = textClient.registerVoice(voice->localPort(), 1000);
            if (!ready.has_value()) {
                { std::ostringstream text; text << "Server did not acknowledge voice registration\n"; fail(text.str()); }
                voice->stop();
                textClient.close();
                return false;
            }
            voice->setMediaPort(ready->mediaPort);
            voice->setIdentity(ready->sessionId, ready->senderId);
            voice->activate();
            { std::ostringstream text; text << "Voice enabled (session " << ready->sessionId
                      << ", sender " << ready->senderId << ")\n"; write(text.str()); }
        }
#else
        if (voiceEnabled) {
            { std::ostringstream text; text << "Voice support is disabled; rebuild with ENABLE_LIVE_AUDIO_CLIENT=ON\n"; fail(text.str()); }
            textClient.close();
            return false;
        }
#endif
        if (videoEnabled) {
            video = std::make_unique<client::VideoClient>(host, videoDevice);
            if (!video->start()) {
                { std::ostringstream text; text << "Failed to start video UDP socket\n"; fail(text.str()); }
                textClient.close();
                return false;
            }
            const auto ready = textClient.registerVideo(video->localPort(), 1000);
            if (!ready.has_value()) {
                { std::ostringstream text; text << "Server did not acknowledge video registration\n"; fail(text.str()); }
                video->stop();
                textClient.close();
                return false;
            }
            video->setMediaPort(ready->mediaPort);
            video->setIdentity(ready->sessionId, ready->senderId);
            if (!video->activate()) {
                { std::ostringstream text; text << "Failed to start webcam capture: " << videoDevice << '\n'; fail(text.str()); }
                video->stop();
                textClient.close();
                return false;
            }
            { std::ostringstream text; text << "Video enabled (session " << ready->sessionId
                      << ", sender " << ready->senderId << ")\n"; write(text.str()); }
        }
#ifdef ENABLE_WAYLAND_SCREEN_CAPTURE
        if (screenShareEnabled) {
            screenVideo = std::make_unique<client::ScreenVideoClient>(host);
            if (!screenVideo->start()) {
                { std::ostringstream text; text << "Failed to start screen-share UDP socket\n"; fail(text.str()); }
                textClient.close();
                return false;
            }
            const auto ready = textClient.registerVideo(screenVideo->localPort(), 1000);
            if (!ready.has_value()) {
                { std::ostringstream text; text << "Server did not acknowledge screen-share registration\n"; fail(text.str()); }
                screenVideo->stop();
                textClient.close();
                return false;
            }
            screenVideo->setMediaPort(ready->mediaPort);
            screenVideo->setIdentity(ready->sessionId, ready->senderId);
            if (!screenVideo->activate()) {
                { std::ostringstream text; text << "Failed to start Wayland screen capture\n"; fail(text.str()); }
                screenVideo->stop();
                textClient.close();
                return false;
            }
            { std::ostringstream text; text << "Screen sharing enabled (session " << ready->sessionId
                      << ", sender " << ready->senderId << ")\n"; write(text.str()); }
        }
#else
        if (screenShareEnabled) {
            { std::ostringstream text; text << "Screen sharing is disabled; rebuild with "
                         "ENABLE_WAYLAND_SCREEN_CAPTURE=ON\n"; fail(text.str()); }
            textClient.close();
            return false;
        }
#endif
        running = true;
        started = true;
        receiver = std::thread([this] { receiveLoop(); });
        return true;
    }

    void pauseMedia() {
#ifdef ENABLE_LIVE_AUDIO_CLIENT
        if (voice) voice->stop();
#endif
        if (video) video->stop();
#ifdef ENABLE_WAYLAND_SCREEN_CAPTURE
        if (screenVideo) screenVideo->stop();
#endif
    }

    struct Notice { bool error; std::string text; };
    void restartMedia(std::vector<Notice>& notices) {
        const auto write = [&](const std::string& text) { notices.push_back({false, text}); };
        const auto fail = [&](const std::string& text) { notices.push_back({true, text}); };

        const auto awaitReady = [&](const std::string& expected) -> std::optional<client::VoiceReady> {
            const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
            while (std::chrono::steady_clock::now() < deadline) {
                const auto response = textClient.receiveLine(250);
                if (!response) continue;
                { std::ostringstream text; text << *response << '\n'; write(text.str()); }
                if (response->starts_with("ROOM_ERROR ")) return std::nullopt;
                const auto ready = client::parseMediaReady(*response, expected);
                if (ready && ready->sessionId == session.currentRoom) return ready;
                if (response->starts_with(expected)) return std::nullopt;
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
                { std::ostringstream text; text << "Voice restart failed; switch rooms to retry.\n"; fail(text.str()); }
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
            { std::ostringstream text; text << "Video restart failed; switch rooms to retry.\n"; fail(text.str()); }
        };
        restartVideo(video);
#ifdef ENABLE_WAYLAND_SCREEN_CAPTURE
        restartVideo(screenVideo);
#endif
    }

    void receiveLoop() {
        while (running) {
            const auto line = textClient.receiveLine(250);
            if (line.has_value()) {
                std::vector<Notice> notices;
                {
                std::lock_guard lock(mediaMutex);
                if (*line == "ROOM_LEFT") {
                    pauseMedia();
                    session.currentRoom = 0;
                } else if (line->starts_with("ROOM_JOINED ")) {
                    std::istringstream response(*line);
                    std::string command;
                    std::uint32_t destination = 0;
                    if (response >> command >> destination && destination != session.currentRoom) {
                        pauseMedia();
                        session.currentRoom = destination;
                        restartMedia(notices);
                    }
                }
                if (*line == "ROOM_LEFT" || line->starts_with("ROOM_JOINED ") ||
                    line->starts_with("ROOM_ERROR ")) {
                    session.transitionPending = false;
                    transitionDone.notify_all();
                }
                notices.push_back({false, *line + "\n"});
                }
                // Release the lifecycle lock before presentation callbacks.
                for (const auto& notice : notices) {
                    if (notice.error) fail(notice.text);
                    else write(notice.text);
                }
            }
        }
    }

    bool execute(const ClientAction& action) {
        std::unique_lock commandLock(mediaMutex);
        if (!transitionDone.wait_for(commandLock, std::chrono::seconds(10),
                                     [&] { return !session.transitionPending; })) {
            commandLock.unlock();
            fail("Room transition timed out.\n");
            return false;
        }
        using Type = ClientAction::Type;
        bool sent = false;
        switch (action.type) {
        case Type::Rooms: sent = textClient.listRooms(); break;
        case Type::Watch: sent = textClient.watchRoom(true); break;
        case Type::Unwatch: sent = textClient.watchRoom(false); break;
        case Type::Leave: sent = textClient.leaveRoom(); session.transitionPending = sent; break;
        case Type::Participants: sent = textClient.listParticipants(); break;
        case Type::Create: sent = textClient.createRoom(action.text); break;
        case Type::Join: sent = textClient.joinRoom(action.room); session.transitionPending = sent; break;
        case Type::Mute:
#ifdef ENABLE_LIVE_AUDIO_CLIENT
            if (voice) {
                voiceMuted = !voiceMuted;
                voice->setMuted(voiceMuted);
                commandLock.unlock();
                write(voiceMuted ? "Microphone muted.\n" : "Microphone unmuted.\n");
            }
#endif
            return true;
        case Type::Message:
            if (!action.text.empty() && !textClient.sendMessage(action.text)) {
                commandLock.unlock();
                fail("Failed to send message\n");
                return false;
            }
            return true;
        }
        if (!sent) { commandLock.unlock(); fail("Failed to send room command\n"); return false; }
        return true;
    }

    void stop() {
    running = false;
    if (receiver.joinable()) receiver.join();
#ifdef ENABLE_LIVE_AUDIO_CLIENT
    if (voice) voice->stop();
#endif
    if (video) video->stop();
#ifdef ENABLE_WAYLAND_SCREEN_CAPTURE
    if (screenVideo) screenVideo->stop();
#endif
    textClient.close();
    if (started) { write("Disconnected.\n"); started = false; }
    }
};

ClientApplication::ClientApplication(ClientConfiguration configuration, ClientEvents events)
    : impl(std::make_unique<Impl>(std::move(configuration), std::move(events))) {}
ClientApplication::~ClientApplication() { impl->stop(); }
bool ClientApplication::start() { return impl->start(); }
bool ClientApplication::execute(const ClientAction& action) { return impl->execute(action); }
void ClientApplication::stop() { impl->stop(); }
}
