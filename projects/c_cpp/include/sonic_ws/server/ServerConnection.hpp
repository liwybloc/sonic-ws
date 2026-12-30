#pragma once

#include <functional>
#include <mutex>
#include <utility>

#include "../Connection.hpp"

namespace sonic_ws {
    class Server;
}

namespace sonic_ws::server {

    class ServerConnection {
        friend Server;

        struct State : Connection {
            explicit State(swb_socket* socket) noexcept : Connection(socket) {}
            using Connection::disconnect;
            using Connection::setPacketCodecs;

            std::mutex mutex;
            bool closed = false;
            std::vector<std::function<void()>> close_handlers;
        };

        std::shared_ptr<State> _state;

        explicit ServerConnection(std::shared_ptr<State> state, std::uint64_t client_id) noexcept
            : _state(std::move(state)), id(client_id) {}

        [[nodiscard]] bool poll() const;
        void notify_closed() const;

    public:
        std::uint64_t id;

        [[nodiscard]] bool send(std::string_view tag, const packets::PacketValue& value = {}) const {
            return _state->send(tag, value);
        }

        template<std::integral T> requires (!std::same_as<T, bool>)
        [[nodiscard]] bool send(std::string_view tag, T value) const {
            return _state->send(tag, value);
        }

        void on_packet(std::function<void(const packets::Packet&)> handler) const {
            _state->on_packet(std::move(handler));
        }

        void on(std::string_view tag, std::function<void(const packets::Packet&)> handler) const {
            _state->on(tag, std::move(handler));
        }

        template<typename Handler>
            requires std::invocable<Handler&> && (!std::invocable<Handler&, const packets::Packet&>)
        void on(std::string_view tag, Handler handler) const {
            _state->on(tag, std::move(handler));
        }

        template<typename T, typename Handler>
        void on(std::string_view tag, Handler handler) const {
            _state->on<T>(tag, std::move(handler));
        }

        template<typename T, typename Handler>
        void on(packets::PacketTag<T> tag, Handler handler) const {
            _state->on(tag, std::move(handler));
        }

        // Use timers from server callbacks, which run on the polling thread.
        [[nodiscard]] Connection::TimerId timeout(Connection::TimerCallback callback, std::uint32_t delay_ms,
                                    bool call_on_close = false) const;
        [[nodiscard]] Connection::TimerId interval(Connection::TimerCallback callback, std::uint32_t delay_ms,
                                     bool call_on_close = false) const;
        void clearTimeout(Connection::TimerId id) const;
        void clearInterval(Connection::TimerId id) const;
        void on_close(std::function<void()> handler) const;
    };

}
