#include "server_runtime.h"

#include <type_traits>
#include <utility>

namespace server {
    ServerRuntime::ServerRuntime(Delivery deliver, ResolvePeer resolve, Close close)
        : application([this, deliver = std::move(deliver), resolve = std::move(resolve), close = std::move(close)]
                      (const ApplicationAction& action) -> std::uint16_t {
            return std::visit([&](const auto& effect) -> std::uint16_t {
                using T = std::decay_t<decltype(effect)>;
                if constexpr (std::is_same_v<T, Deliver>) {
                    deliver(effect.connection, effect.message);
                    return 0;
                } else if constexpr (std::is_same_v<T, RevokeMedia>) {
                    media.revoke(effect);
                    return 0;
                } else if constexpr (std::is_same_v<T, CloseTransport>) {
                    close(effect.connection);
                    return 0;
                } else {
                    return media.registerMedia(effect, resolve(effect.connection));
                }
            }, action);
        }) {}
}
