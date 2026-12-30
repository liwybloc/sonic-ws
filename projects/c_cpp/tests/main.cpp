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

#include <exception>
#include <iostream>
#include <string_view>

#include "Test.hpp"

int main(int argc, char** argv) try {
    const std::string_view suite = argc == 2 ? argv[1] : "";
    if (suite.empty() || suite == "packets")
        tests::packets();
    if (suite.empty() || suite == "connections")
        tests::connections();
    if (suite.empty() || suite == "timers")
        tests::timers();
    if (!suite.empty() && suite != "packets" && suite != "connections" && suite != "timers")
        throw std::invalid_argument("Unknown test suite");
    std::cout << "All tests passed!" << std::endl;
    return 0;
} catch (const std::exception& error) {
    std::cerr << "SonicWS native test failed: " << error.what() << '\n';
    return 1;
}
