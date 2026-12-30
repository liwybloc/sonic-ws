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

#include <functional>
#include <stdexcept>

namespace tests {

    inline void require(bool condition, const char* message) {
        if (!condition)
            throw std::runtime_error(message);
    }

    template<typename Error, typename Action>
    void requireThrows(Action action, const char* message) {
        try {
            std::invoke(action);
        } catch (const Error&) {
            return;
        }
        throw std::runtime_error(message);
    }

    void packets();
    void connections();
    void timers();

}
