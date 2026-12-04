#pragma once

#include "client_action.h"
#include "client_configuration.h"

#include <functional>
#include <memory>
#include <string>

namespace client {
    // Output sinks can be supplied by a terminal or another presentation layer.
    // Called synchronously on the command or receiver thread; sinks must outlive
    // the application and must not re-enter it. start/execute/stop belong to one
    // command thread; the application owns its single control receiver.
    struct ClientEvents {
        std::function<void(const std::string&)> output;
        std::function<void(const std::string&)> error;
        std::function<void(bool generalRoom)> readyForMedia = [](bool) {};
    };

    class ClientApplication {
    public:
        ClientApplication(ClientConfiguration configuration, ClientEvents events);
        ~ClientApplication();
        ClientApplication(const ClientApplication&) = delete;
        ClientApplication& operator=(const ClientApplication&) = delete;
        bool start();
        // The terminal waits before parsing even invalid input, preserving the
        // original transition/error ordering. execute also enforces this gate.
        bool waitForTransition();
        bool execute(const ClientAction& action);
        void stop();
    private:
        struct Impl;
        std::unique_ptr<Impl> impl;
    };
}
