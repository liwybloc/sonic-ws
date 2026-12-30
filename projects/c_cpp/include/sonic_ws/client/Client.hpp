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

#include "ClientConnection.hpp"
#include "../packets/PacketCollection.hpp"
#include "sonic_ws/util/Utils.hpp"

namespace sonic_ws {

    using ClientSettings = utils::Properties<
        int,
        std::string,
        packets::PacketCollection
    >;

    class Client {

        std::uint16_t _port;
        utils::IPv4 _host;
        std::shared_ptr<const packets::PacketCodec> _client_packets, _server_packets;
        client::ClientConnection _connection;

    public:

        explicit Client(const ClientSettings& settings);

        [[nodiscard]] std::uint16_t port() const { return _port; }
        [[nodiscard]] const utils::IPv4& host() const { return _host; }

        client::ClientConnection& connect();
        [[nodiscard]] client::ClientConnection& connection() noexcept { return _connection; }
        [[nodiscard]] const client::ClientConnection& connection() const noexcept { return _connection; }
        [[nodiscard]] bool isConnected() const noexcept { return !_connection.isClosed(); }

    };

}
