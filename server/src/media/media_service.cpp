#include "media_service.h"

#include <chrono>
#include <iostream>

namespace server {
    MediaService::~MediaService() { stop(); }

    bool MediaService::start() {
        std::lock_guard lock(mutex);
        if (!audio.start()) {
            std::cerr << "Failed to start UDP audio transport\n";
            return false;
        }
        std::cout << "Audio UDP relay listening on port " << audio.port() << '\n';
        if (!video.start()) {
            std::cerr << "Failed to start UDP video transport\n";
            return false;
        }
        std::cout << "Video UDP relay listening on port " << video.port() << std::endl;
        running = true;
        worker = std::thread(&MediaService::run, this);
        return true;
    }

    void MediaService::run() {
        while (running) {
            std::optional<media::AudioPacket> packet;
            std::optional<media::VideoFrame> frame;
            {
                std::lock_guard lock(mutex);
                packet = audio.receive(1);
                frame = video.receive(1);
            }
            if (packet) { std::lock_guard lock(mutex); audio.forward(*packet); }
            if (frame) { std::lock_guard lock(mutex); video.forward(*frame); }
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }

    void MediaService::stop() {
        running = false;
        if (worker.joinable()) worker.join();
        std::lock_guard lock(mutex);
        audio.close();
        video.close();
        registrations.clear();
    }

    std::uint16_t MediaService::registerMedia(const RegisterMedia& request, sockaddr_in endpoint) {
        endpoint.sin_port = htons(request.port);
        std::lock_guard lock(mutex);
        auto it = registrations.try_emplace(request.connection,
            Registration{request.room, request.participant}).first;
        auto& registration = it->second;
        if (request.kind == RegisterMedia::Kind::Voice) {
            audio.registerParticipant(request.room, request.participant, endpoint);
            registration.voice = true;
            return audio.port();
        }
        video.registerParticipant(request.room, request.participant, endpoint);
        registration.video = true;
        return video.port();
    }

    void MediaService::revoke(const RevokeMedia& request) {
        // Room changes revoke both planes atomically. Disconnect preserves the
        // original separate audio/video lock scopes. Registration mutations
        // belong to the control thread, so the iterator survives that gap.
        std::unique_lock lock(mutex);
        const auto it = registrations.find(request.connection);
        if (it == registrations.end()) return;
        const auto& registration = it->second;
        if (registration.voice) audio.unregisterSender(registration.room, registration.participant);
        if (request.reason == RevokeMedia::Reason::Disconnect && registration.voice && registration.video) {
            lock.unlock();
            lock.lock();
        }
        if (registration.video) video.unregisterParticipant(registration.room, registration.participant);
        registrations.erase(it);
    }

    std::uint16_t MediaService::audioPort() const { std::lock_guard lock(mutex); return audio.port(); }
    std::uint16_t MediaService::videoPort() const { std::lock_guard lock(mutex); return video.port(); }
}
