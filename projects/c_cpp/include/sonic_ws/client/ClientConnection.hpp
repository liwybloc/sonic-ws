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

#include "../Connection.hpp"

namespace sonic_ws {
    class Client;
}

namespace sonic_ws::client {

    class ClientConnection final : public Connection {
        friend Client;

        ClientConnection() = default;
        explicit ClientConnection(swb_socket* socket) noexcept : Connection(socket) {}
    };

}
