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
#include <stdexcept>
#include <type_traits>

#include "Utils.hpp"

namespace sonic_ws::utils::substitution {

    template<auto Min, auto Max>
    inline constexpr auto range = [](const auto& v) { return v >= Min && v <= Max; };

    template<typename Properties>
    class Environment {

        const Properties& properties;
        std::string errors;

    public:

        explicit Environment(const Properties& properties) : properties(properties) {}

        template<typename T, typename Predicate = decltype(none)>
        bool require(const std::string& key, T& output, Predicate predicate = {}, const std::string& message = "contains an invalid value");

        template<typename T, typename Predicate = decltype(none)>
        bool optional(const std::string& key, T& output, const std::type_identity_t<T>& defaultValue, Predicate predicate = {}, const std::string& message = "contains an invalid value");

        void error(const std::string& message) {
            errors += "\n  - " + message;
        }

        bool check(const bool condition, const std::string& message) {
            if (!condition) error(message);
            return condition;
        }

        [[nodiscard]] bool valid() const noexcept {
            return errors.empty();
        }

        [[nodiscard]] const std::string& getErrors() const noexcept {
            return errors;
        }

        void verify(const std::string& message) const {
            if (!valid())
                throw std::invalid_argument(message + errors);
        }

    };

    template<typename Properties>
    template<typename T, typename Predicate>
    bool Environment<Properties>::require(
        const std::string& key,
        T& output,
        Predicate predicate,
        const std::string& message
    ) {
        const auto it = properties.find(key);

        if (it == properties.end()) {
            error("Missing required property '" + key + "'");
            return false;
        }

        const auto* value = std::get_if<T>(&it->second);

        if (!value) {
            error("Invalid type for property '" + key + "'");
            return false;
        }

        if (!predicate(*value)) {
            error("'" + key + "' " + message);
            return false;
        }

        output = *value;
        return true;
    }

    template<typename Properties>
    template<typename T, typename Predicate>
    bool Environment<Properties>::optional(const std::string& key, T& output, const std::type_identity_t<T>& defaultValue, Predicate predicate, const std::string& message) {
        if (!properties.contains(key)) {
            if (!predicate(defaultValue)) {
                error("'" + key + "' " + message);
                return false;
            }

            output = defaultValue;
            return true;
        }

        return require(key, output, predicate, message);
    }

    template<typename Properties>
    auto env(const Properties& properties) {
        return Environment<Properties>(properties);
    }

}