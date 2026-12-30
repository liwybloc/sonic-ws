#include "sonic_ws/packets/PacketSchema.hpp"

namespace sonic_ws::packets {

    PacketSchema::PacketSchema(const PacketProperties &properties) {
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

        if (type == types::ENUMS) {
            sub.require("enum_values", enum_values, utils::nonEmpty, "cannot be empty");
        }

        sub.verify("Invalid packet definition:");
    }

}
