#pragma once

#include "application/server_application.h"
#include "network/audio_udp_transport.h"
#include "network/video_udp_transport.h"

#include <atomic>
#include <mutex>
#include <netinet/in.h>
#include <thread>
#include <unordered_map>

namespace server {
    class MediaService {
    public:
        ~MediaService();
        bool start();
        void stop();
        std::uint16_t audioPort() const;
        std::uint16_t videoPort() const;
        std::uint16_t registerMedia(const RegisterMedia& request, sockaddr_in endpoint);
        void revoke(const RevokeMedia& request);
    private:
        void run();
        struct Registration {
            std::uint32_t room;
            std::uint32_t participant;
            bool voice = false;
            bool video = false;
        };
        // Sole coordinator of registration state; transports retain their
        // existing packet authorization/endpoint structures under this mutex.
        mutable std::mutex mutex;
        media::AudioUdpTransport audio;
        media::VideoUdpTransport video;
        std::unordered_map<ConnectionId, Registration> registrations;
        std::atomic_bool running{false};
        std::thread worker;
    };
}
