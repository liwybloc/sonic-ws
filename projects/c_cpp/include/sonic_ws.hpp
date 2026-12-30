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

#include "sonic_ws.h"
#include "sonic_ws/Connection.hpp"
#include "sonic_ws/client/Client.hpp"
#include "sonic_ws/server/Server.hpp"
#include "sonic_ws/packets/PacketCollection.hpp"
#include "sonic_ws/server/ServerConnection.hpp"

namespace sonic_ws {

    [[nodiscard]]
    inline uint32_t version() noexcept {
        return sonic_ws_version();
    }

}
