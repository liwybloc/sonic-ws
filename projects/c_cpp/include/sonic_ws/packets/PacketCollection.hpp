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

#include <algorithm>
#include <stdexcept>
#include <string_view>
#include <vector>
#include <utility>

#include "PacketSchema.hpp"

namespace sonic_ws::packets {

    class PacketCollection {

        std::vector<PacketSchema> packets;

    public:

        PacketCollection() = default;

        explicit PacketCollection(std::vector<PacketSchema> packets)
            : packets(std::move(packets)) {}

        [[nodiscard]] const auto& getPackets() const noexcept {
            return packets;
        }

        [[nodiscard]] auto size() const noexcept {
            return packets.size();
        }

        [[nodiscard]] bool empty() const noexcept {
            return packets.empty();
        }

        [[nodiscard]] std::string_view tag(std::string_view name) const {
            const auto packet = std::ranges::find(packets, name, &PacketSchema::tag);
            if (packet == packets.end())
                throw std::invalid_argument("Unknown packet tag: " + std::string(name));
            return packet->tag;
        }

        [[nodiscard]] auto begin() const noexcept {
            return packets.cbegin();
        }

        [[nodiscard]] auto end() const noexcept {
            return packets.cend();
        }

        [[nodiscard]] const PacketSchema& operator[](const std::size_t index) const {
            return packets[index];
        }

    };

}
