/*
 * Copyright (c) 2026 Lily (liwybloc)
 *
 * Licensed for personal, non-commercial use only. Commercial use, redistribution, sublicensing, sale, rental, lease,
 * or inclusion in a paid product or service is prohibited without prior
 * written permission from the copyright holder.
 *
 * See the LICENSE file in the project root for the full license terms.
 *
 * License-Identifier: LicenseRef-Lily-Personal-NonCommercial-2026
 */

#pragma once
#include <concepts>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#include "packets/Packet.hpp"

struct swb_socket;

namespace sonic_ws {

    namespace packets {
        class PacketCodec;
    }

    class Connection {
    public:
        using PacketHandler = std::function<void(const packets::Packet&)>;

    private:
        struct SocketDeleter {
            void operator()(swb_socket* socket) const noexcept;
        };

        std::unique_ptr<swb_socket, SocketDeleter> _socket;
        struct Timers;
        std::shared_ptr<Timers> _timers;
        std::shared_ptr<const packets::PacketCodec> _inbound, _outbound;
        std::map<std::string, std::shared_ptr<PacketHandler>, std::less<>> _packet_handlers;
        std::shared_ptr<PacketHandler> _packet_handler;
        bool _closing = false;

        void dispatch_packet(std::span<const std::uint8_t> data);

    protected:
        explicit Connection(swb_socket* socket) noexcept;
        void disconnect() noexcept;
        void setPacketCodecs(std::shared_ptr<const packets::PacketCodec> inbound,
                             std::shared_ptr<const packets::PacketCodec> outbound) noexcept;

    public:
        using TimerId = std::uint64_t;
        using TimerCallback = std::function<void()>;

        enum class EventKind { Binary, Text, Close, Error };

        struct Event {
            EventKind kind;
            std::uint16_t code;
            std::vector<std::uint8_t> data;
        };

        std::uint8_t id = 0;
        std::string name;

        Connection() = default;
        virtual ~Connection() = default;

        Connection(const Connection&) = delete;
        Connection& operator=(const Connection&) = delete;
        Connection(Connection&&) noexcept = default;
        Connection& operator=(Connection&&) noexcept = default;

        [[nodiscard]] bool raw_send(std::span<const std::uint8_t> data) const;
        [[nodiscard]] bool send(std::string_view tag, const packets::PacketValue& value = {}) const;

        template<std::integral T> requires (!std::same_as<T, bool>)
        [[nodiscard]] bool send(std::string_view tag, T value) const {
            using Integer = std::conditional_t<std::signed_integral<T>, std::int64_t, std::uint64_t>;
            return send(tag, packets::PacketValue(static_cast<Integer>(value)));
        }

        void on_packet(PacketHandler handler);
        void on(std::string_view tag, PacketHandler handler);

        template<typename Handler>
            requires std::invocable<Handler&> && (!std::invocable<Handler&, const packets::Packet&>)
        void on(std::string_view tag, Handler handler) {
            on(tag, [handler = std::move(handler)](const packets::Packet&) mutable {
                std::invoke(handler);
            });
        }

        template<typename T, typename Handler>
        void on(std::string_view tag, Handler handler) {
            on(tag, [handler = std::move(handler)](const packets::Packet& packet) mutable {
                std::invoke(handler, std::get<T>(packet.value));
            });
        }

        template<typename T, typename Handler>
        void on(packets::PacketTag<T> tag, Handler handler) {
            on<T>(tag.name, std::move(handler));
        }

        bool close(std::uint16_t code = 1000, std::string_view reason = {});

        // Schedule and clear timers on the same thread that calls poll().
        // A disconnected connection returns timer ID 0.
        TimerId timeout(TimerCallback callback, std::uint32_t delay_ms, bool call_on_close = false);
        TimerId interval(TimerCallback callback, std::uint32_t delay_ms, bool call_on_close = false);
        void clearTimeout(TimerId id);
        void clearInterval(TimerId id);

        [[nodiscard]] std::optional<Event> poll(std::uint32_t wait_ms = 0);
        [[nodiscard]] bool isClosed() const noexcept;
    };

}
