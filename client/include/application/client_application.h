#pragma once

#include "client_action.h"
#include "client_configuration.h"

#include <functional>
#include <memory>
#include <string>

namespace client {
    // Output sinks can be supplied by a terminal or another presentation layer.
    // Called synchronously on the command or receiver thread; sinks must outlive
    // the application and must not call lifecycle methods from the receiver.
    struct ClientEvents {
        std::function<void(const std::string&)> output;
        std::function<void(const std::string&)> error;
    };

    class ClientApplication {
    public:
        ClientApplication(ClientConfiguration configuration, ClientEvents events);
        ~ClientApplication();
        ClientApplication(const ClientApplication&) = delete;
        ClientApplication& operator=(const ClientApplication&) = delete;
        bool start();
        bool execute(const ClientAction& action);
        void stop();
    private:
        struct Impl;
        std::unique_ptr<Impl> impl;
    };
}
