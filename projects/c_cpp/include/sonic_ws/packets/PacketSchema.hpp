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

#include <string>

#include "Types.hpp"
#include "Packet.hpp"
#include "../util/Substitution.hpp"

namespace sonic_ws::packets {

    using PacketProperties = utils::Properties<
        std::string,
        types::Type,
        int,
        std::int64_t,
        double,
        bool,
        PacketItems
    >;

    struct PacketSchema {

        std::string tag;
        types::Type type = types::NONE;

        int data_max = 1;
        int data_min = 1;
        PacketItems enum_values;

        explicit PacketSchema(const PacketProperties& properties);

    };

}
