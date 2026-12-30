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

#include "sonic_ws/server/ServerConnection.hpp"

#include <iostream>

namespace sonic_ws::server {

    Connection::TimerId ServerConnection::timeout(Connection::TimerCallback callback,
                                                  std::uint32_t delay_ms, bool call_on_close) const {
        return _state->timeout(std::move(callback), delay_ms, call_on_close);
    }

    Connection::TimerId ServerConnection::interval(Connection::TimerCallback callback,
                                                   std::uint32_t delay_ms, bool call_on_close) const {
        return _state->interval(std::move(callback), delay_ms, call_on_close);
    }

    void ServerConnection::clearTimeout(Connection::TimerId id) const {
        _state->clearTimeout(id);
    }

    void ServerConnection::clearInterval(Connection::TimerId id) const {
        _state->clearInterval(id);
    }

    void ServerConnection::on_close(std::function<void()> handler) const {
        {
            const std::lock_guard lock(_state->mutex);
            if (!_state->closed) {
                _state->close_handlers.push_back(std::move(handler));
                return;
            }
        }
        handler();
    }

    bool ServerConnection::poll() const {
        (void)_state->poll();
        return !_state->isClosed();
    }

    void ServerConnection::notify_closed() const {
        _state->disconnect();
        std::vector<std::function<void()>> handlers;
        {
            const std::lock_guard lock(_state->mutex);
            _state->closed = true;
            handlers.swap(_state->close_handlers);
        }
        for (const auto& handler : handlers) {
            try {
                handler();
            } catch (const std::exception& error) {
                std::clog << "SonicWS close callback failed: " << error.what() << '\n';
            } catch (...) {
                std::clog << "SonicWS close callback failed\n";
            }
        }
    }
}
