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

#include "sonic_ws/Connection.hpp"

#include <algorithm>
#include <chrono>
#include <iostream>
#include <map>
#include <stdexcept>
#include <utility>

#include <boost/asio/io_context.hpp>
#include <boost/asio/steady_timer.hpp>

#include "detail/backend.h"
#include "detail/packet_codec.hpp"

namespace sonic_ws {

    struct Connection::Timers {
        using Milliseconds = std::chrono::milliseconds;

        struct Timer {
            boost::asio::steady_timer timer;
            Milliseconds delay;
            TimerCallback callback;
            bool repeat;
            bool call_on_close;
        };

        boost::asio::io_context context;
        std::map<TimerId, std::shared_ptr<Timer>> pending;
        TimerId next_id = 1;
        bool dispatching = false;

        static void invoke(const TimerCallback& callback) noexcept {
            try {
                callback();
            } catch (const std::exception& error) {
                std::clog << "SonicWS timer callback failed: " << error.what() << '\n';
            } catch (...) {
                std::clog << "SonicWS timer callback failed\n";
            }
        }

        void arm(TimerId id, Timer& entry) {
            entry.timer.expires_after(entry.delay);
            entry.timer.async_wait([this, id](const boost::system::error_code& error) {
                if (error)
                    return;
                const auto found = pending.find(id);
                if (found == pending.end())
                    return;

                const auto timer = found->second;
                if (!timer->repeat)
                    pending.erase(found);
                invoke(timer->callback);
                if (timer->repeat && pending.contains(id))
                    arm(id, *timer);
            });
        }

        TimerId add(TimerCallback callback, Milliseconds delay, bool repeat, bool call_on_close) {
            const auto id = next_id++;
            auto timer = std::make_shared<Timer>(Timer{
                boost::asio::steady_timer(context), delay, std::move(callback), repeat, call_on_close
            });
            arm(id, *timer);
            pending.emplace(id, std::move(timer));
            return id;
        }

        std::uint32_t limit_wait(std::uint32_t wait_ms) const {
            auto wait = Milliseconds(wait_ms);
            const auto now = std::chrono::steady_clock::now();
            for (const auto& entry : pending) {
                const auto remaining = std::chrono::ceil<Milliseconds>(entry.second->timer.expiry() - now);
                wait = std::min(wait, std::max(Milliseconds::zero(), remaining));
            }
            return static_cast<std::uint32_t>(wait.count());
        }

        void poll() {
            if (dispatching)
                return;
            dispatching = true;
            try {
                context.restart();
                context.poll();
            } catch (...) {
                dispatching = false;
                throw;
            }
            dispatching = false;
        }

        void stop() noexcept {
            decltype(pending) cancelled;
            cancelled.swap(pending);
            for (const auto& entry : cancelled) {
                if (entry.second->call_on_close)
                    invoke(entry.second->callback);
            }
        }
    };

    Connection::Connection(swb_socket* socket) noexcept : _socket(socket) {}

    void Connection::setPacketCodecs(std::shared_ptr<const packets::PacketCodec> inbound,
                                     std::shared_ptr<const packets::PacketCodec> outbound) noexcept {
        _inbound = std::move(inbound);
        _outbound = std::move(outbound);
    }

    bool Connection::send(std::string_view tag, const packets::PacketValue& value) const {
        if (isClosed() || _closing)
            return false;
        if (!_outbound)
            throw std::logic_error("No outbound packet schemas configured");
        return raw_send(_outbound->encode(tag, value));
    }

    void Connection::on_packet(PacketHandler handler) {
        _packet_handler = handler ? std::make_shared<PacketHandler>(std::move(handler)) : nullptr;
    }

    void Connection::on(std::string_view tag, PacketHandler handler) {
        if (!_inbound)
            throw std::logic_error("No inbound packet schemas configured");
        if (handler) {
            _packet_handlers.insert_or_assign(std::string(tag), std::make_shared<PacketHandler>(std::move(handler)));
        } else if (const auto found = _packet_handlers.find(tag); found != _packet_handlers.end()) {
            _packet_handlers.erase(found);
        }
    }

    void Connection::dispatch_packet(std::span<const std::uint8_t> data) {
        if (!_inbound || _inbound->empty())
            return;

        const auto packet = _inbound->decode(data);
        const auto found = _packet_handlers.find(packet.tag);
        const auto handler = found == _packet_handlers.end() ? nullptr : found->second;
        const auto any_packet = _packet_handler;
        if (handler)
            (*handler)(packet);
        if (any_packet)
            (*any_packet)(packet);
    }

    void Connection::disconnect() noexcept {
        _socket.reset();
        _packet_handlers.clear();
        _packet_handler.reset();
        if (auto timers = std::move(_timers))
            timers->stop();
    }

    Connection::TimerId Connection::timeout(TimerCallback callback, std::uint32_t delay_ms, bool call_on_close) {
        if (isClosed())
            return 0;
        if (!_timers)
            _timers = std::make_shared<Timers>();
        return _timers->add(std::move(callback), Timers::Milliseconds(delay_ms), false, call_on_close);
    }

    Connection::TimerId Connection::interval(TimerCallback callback, std::uint32_t delay_ms, bool call_on_close) {
        if (isClosed())
            return 0;
        if (!_timers)
            _timers = std::make_shared<Timers>();
        return _timers->add(std::move(callback), Timers::Milliseconds(std::max(delay_ms, 1u)), true, call_on_close);
    }

    void Connection::clearTimeout(TimerId id) {
        if (_timers)
            _timers->pending.erase(id);
    }

    void Connection::clearInterval(TimerId id) {
        clearTimeout(id);
    }

    void Connection::SocketDeleter::operator()(swb_socket* socket) const noexcept {
        swb_socket_free(socket);
    }

    bool Connection::raw_send(std::span<const std::uint8_t> data) const {
        if (isClosed() || _closing)
            return false;

        const auto status = swb_send(_socket.get(), SWB_BINARY, data.data(), data.size());
        if (status == SWB_AGAIN || status == SWB_CLOSED)
            return false;
        if (status != SWB_OK)
            throw std::runtime_error(swb_last_error());
        return true;
    }

    bool Connection::close(std::uint16_t code, std::string_view reason) {
        if (isClosed() || _closing)
            return true;

        const auto status = swb_close(_socket.get(), code,
            reinterpret_cast<const std::uint8_t*>(reason.data()), reason.size());
        if (status == SWB_AGAIN)
            return false;
        if (status != SWB_OK && status != SWB_CLOSED)
            throw std::runtime_error(swb_last_error());

        _closing = true;
        return true;
    }

    std::optional<Connection::Event> Connection::poll(std::uint32_t wait_ms) {
        if (isClosed())
            return std::nullopt;

        const auto timers = _timers;
        if (timers)
            wait_ms = timers->limit_wait(wait_ms);

        swb_event_t* raw_event = nullptr;
        const auto status = swb_poll(_socket.get(), wait_ms, &raw_event);
        if (status == SWB_AGAIN || status == SWB_TIMEOUT) {
            if (timers)
                timers->poll();
            return std::nullopt;
        }
        if (status == SWB_CLOSED) {
            disconnect();
            return std::nullopt;
        }
        if (status != SWB_OK)
            throw std::runtime_error(swb_last_error());

        const std::unique_ptr<swb_event_t, decltype(&swb_event_free)> event(raw_event, swb_event_free);
        std::uint32_t kind;
        std::uint16_t code;
        const std::uint8_t* data;
        std::size_t size;
        if (swb_event_view(event.get(), &kind, &code, &data, &size) != SWB_OK)
            throw std::runtime_error(swb_last_error());

        EventKind event_kind;
        switch (kind) {
            case SWB_BINARY: event_kind = EventKind::Binary; break;
            case SWB_TEXT: event_kind = EventKind::Text; break;
            case SWB_CLOSE: event_kind = EventKind::Close; break;
            case SWB_ERROR: event_kind = EventKind::Error; break;
            default: throw std::runtime_error("Unknown WebSocket event kind");
        }
        if (event_kind == EventKind::Close || event_kind == EventKind::Error) {
            disconnect();
        } else {
            if (event_kind == EventKind::Binary)
                dispatch_packet({data, size});
            if (timers)
                timers->poll();
        }

        return Event{event_kind, code, {data, data + size}};
    }

    bool Connection::isClosed() const noexcept {
        return _socket == nullptr;
    }
}
