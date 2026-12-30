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

#include "sonic_ws/util/Utils.hpp"

#include <charconv>
#include <stdexcept>

namespace sonic_ws::utils {

    IPv4 parseIPv4(std::string_view address) {
        std::array<std::uint8_t, 4> result{};

        for (std::size_t i = 0; i < result.size(); ++i) {
            const auto separator = address.find('.');
            const auto part = address.substr(0, separator);

            unsigned int value = 0;

            if (part.empty())
                throw std::invalid_argument("Invalid IPv4 address");

            const auto [ptr, ec] = std::from_chars(
                part.data(),
                part.data() + part.size(),
                value
            );

            if (ec != std::errc{} ||
                ptr != part.data() + part.size() ||
                value > 255)
                throw std::invalid_argument("Invalid IPv4 address");

            result[i] = static_cast<std::uint8_t>(value);

            if (i == 3) {
                if (separator != std::string_view::npos)
                    throw std::invalid_argument("Invalid IPv4 address");
            } else {
                if (separator == std::string_view::npos)
                    throw std::invalid_argument("Invalid IPv4 address");

                address.remove_prefix(separator + 1);
            }
        }

        return result;
    }

}
