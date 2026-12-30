#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace sonic_ws::packets {

    using PacketScalar = std::variant<std::monostate, bool, std::int64_t, std::uint64_t,
                                      float, double, std::string>;
    using PacketItems = std::vector<PacketScalar>;
    using PacketBytes = std::vector<std::uint8_t>;
    using PacketValue = std::variant<std::monostate, bool, std::int64_t, std::uint64_t,
                                     float, double, std::string, PacketBytes, PacketItems>;

    template<typename T>
    struct PacketTag {
        std::string_view name;
    };

    struct Packet {
        std::string tag;
        PacketValue value;
    };

}
