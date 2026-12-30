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

#include "sonic_ws/server/Server.hpp"

#include <algorithm>
#include <iostream>
#include <stdexcept>
#include <string>

#include "detail/backend.h"
#include "detail/packet_codec.hpp"

namespace sonic_ws {
    Server::Server(const ServerSettings &settings) {
        using namespace utils;

        auto sub = substitution::env(settings);

        int rawPort = 25565;
        std::string rawHost = "0.0.0.0";

        sub.optional("port", rawPort, 3001,
            utils::substitution::range<1, 65535>,
            "must be between 1 and 65535");

        sub.optional("host", rawHost, std::string("0.0.0.0"),
            nonEmpty, "cannot be empty");

        sub.require("client_packets", _cp);
        sub.require("server_packets", _sp);

        sub.verify("Invalid server configuration:");

        _port = static_cast<std::uint16_t>(rawPort);
        _host = parseIPv4(rawHost);
    }

    void Server::on_connect(std::function<void(server::ServerConnection)> handler) {
        const std::lock_guard lock(_lifecycle);
        if (_listener)
            throw std::logic_error("Register the connect callback before listening");
        _connect_handler = std::move(handler);
    }

    void Server::listen() {
        const std::lock_guard lock(_lifecycle);
        if (_listener)
            return;

        const auto inbound = std::make_shared<const packets::PacketCodec>(_cp);
        const auto outbound = std::make_shared<const packets::PacketCodec>(_sp);
        const auto address = std::to_string(_host[0]) + "." +
            std::to_string(_host[1]) + "." + std::to_string(_host[2]) + "." +
            std::to_string(_host[3]) + ":" + std::to_string(_port);
        constexpr swb_options_t options = SWB_OPTIONS_DEFAULT;
        swb_listener_t* listener = nullptr;
        if (swb_listen(reinterpret_cast<const std::uint8_t*>(address.data()),
                       address.size(), &options, &listener) != SWB_OK)
            throw std::runtime_error("Could not listen on " + address + ": " + swb_last_error());

        std::shared_ptr<swb_listener> bound(listener, ListenerDeleter{});
        _worker = std::jthread([bound, inbound, outbound, handler = _connect_handler](std::stop_token stop) mutable {
            run(stop, std::move(bound), inbound, outbound, handler);
        });
        _listener = std::move(bound);
    }

    void Server::run(std::stop_token stop, std::shared_ptr<swb_listener> listener,
                     const std::shared_ptr<const packets::PacketCodec>& inbound,
                     const std::shared_ptr<const packets::PacketCodec>& outbound,
                     const std::function<void(server::ServerConnection)>& handler) {
        std::vector<server::ServerConnection> clients;
        std::uint64_t next_id = 0;
        while (!stop.stop_requested()) {
            try {
                swb_socket_t* socket = nullptr;
                if (swb_accept(listener.get(), 10, &socket) == SWB_OK) {
                    std::unique_ptr<swb_socket_t, decltype(&swb_socket_free)> accepted(socket, swb_socket_free);
                    if (!stop.stop_requested()) {
                        auto state = std::make_shared<server::ServerConnection::State>(accepted.get());
                        accepted.release();
                        state->setPacketCodecs(inbound, outbound);
                        clients.push_back(server::ServerConnection(std::move(state), next_id++));
                        if (handler)
                            handler(clients.back());
                    }
                }
            } catch (const std::exception& error) {
                std::clog << "SonicWS connect callback failed: " << error.what() << '\n';
            } catch (...) {
                std::clog << "SonicWS connect callback failed\n";
            }

            std::erase_if(clients, [](server::ServerConnection& client) {
                try {
                    if (client.poll())
                        return false;
                } catch (const std::exception& error) {
                    std::clog << "SonicWS client poll failed: " << error.what() << '\n';
                }
                client.notify_closed();
                return true;
            });
        }
        listener.reset();
        for (auto& client : clients)
            client.notify_closed();
    }

    void Server::close() noexcept {
        std::jthread worker;
        {
            const std::lock_guard lock(_lifecycle);
            _worker.request_stop();
            _listener.reset();
            worker = std::move(_worker);
        }
        if (!worker.joinable())
            return;
        if (worker.get_id() == std::this_thread::get_id())
            worker.detach();
        else
            worker.join();
    }

    bool Server::isListening() const noexcept {
        const std::lock_guard lock(_lifecycle);
        return _listener != nullptr;
    }

    void Server::ListenerDeleter::operator()(swb_listener* listener) const noexcept {
        swb_listener_free(listener);
    }

    Server::~Server() {
        close();
    }

}
