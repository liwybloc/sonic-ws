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

#include <array>
#include <string_view>
#include <utility>
#include <type_traits>

namespace sonic_ws::utils::reflection {

    template<auto V>
    consteval bool isNamed() {
        constexpr std::string_view signature = __PRETTY_FUNCTION__;
        constexpr auto marker = signature.find("V = ");

        // ReSharper disable once CppStaticAssertFailure
        static_assert(marker != std::string_view::npos, "Unsupported compiler signature format");

        constexpr auto start = marker + 4;
        constexpr auto value = signature.substr(
            start,
            signature.find_first_of(";]", start) - start
        );

        return value.find('(') == std::string_view::npos;
    }

    template<typename E, std::size_t... I>
    consteval auto generateTable(std::index_sequence<I...>) {
        return std::array{
            isNamed<static_cast<E>(I)>()...
        };
    }

    template<typename E, std::size_t Max = 255>
    inline constexpr auto enumTable = generateTable<E>(std::make_index_sequence<Max + 1>{});

    template<typename E, std::size_t Max = 255>
    constexpr bool contains(E value) noexcept {
        static_assert(std::is_enum_v<E>);

        const auto index = static_cast<std::size_t>(value);

        return index <= Max && enumTable<E, Max>[index];
    }

}
