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
#include <variant>
#include <unordered_map>
#include <cstdint>
#include <array>
#include <string_view>

#include "Reflection.hpp"

namespace sonic_ws::types {
    enum class Type : std::uint8_t;
}

namespace sonic_ws::utils {

    using IPv4 = std::array<std::uint8_t, 4>;
    using IPv6 = std::array<std::uint8_t, 6>;

    inline constexpr auto nonEmpty = [](const auto& v) { return !v.empty(); };
    inline constexpr auto nonNegative = [](const auto& v) { return v >= 0; };
    inline constexpr auto positive = [](const auto& v) { return v > 0; };
    inline constexpr auto none = [](const auto&) { return true; };

    inline constexpr auto validEnum = [](const auto& v) {
        return reflection::contains(v);
    };

    template<typename... Types>
    using Property = std::variant<Types...>;

    template<typename... Types>
    using Properties = std::unordered_map<
        std::string,
        Property<Types...>
    >;

    IPv4 parseIPv4(std::string_view address);

}
