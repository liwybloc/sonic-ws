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

#include "sonic_ws/packets/Packet.hpp"

namespace sonic_ws::packets {

    Packet::Packet(const PacketProperties &properties) {
        auto sub = utils::substitution::env(properties);

        sub.require("tag", tag, utils::nonEmpty, "cannot be empty");
        sub.require("type", type, types::isType, "is not a valid packet type");

        const bool vmax = sub.optional(
            "data_max", data_max, 1, utils::nonNegative, "cannot be negative"
        );

        const bool vmin = sub.optional(
            "data_min", data_min, data_max, utils::nonNegative, "cannot be negative"
        );

        if (vmin && vmax) sub.check(data_min <= data_max, "'data_min' cannot exceed 'data_max'");

        sub.verify("Invalid packet definition:");
    }

}
