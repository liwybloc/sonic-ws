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

#include "Test.hpp"

#include <string>

#include "detail/packet_codec.hpp"

namespace tests {

    void packets() {
        using namespace sonic_ws;
        using namespace sonic_ws::packets;

        require(types::isType(types::STRINGS), "String alias must be a valid packet type");
        require(!types::isType(static_cast<types::Type>(15)), "Reserved type 15 was accepted");
        require(!types::isType(static_cast<types::Type>(16)), "Reserved type 16 was accepted");
        require(!types::isType(static_cast<types::Type>(255)), "Unknown packet type was accepted");

        requireThrows<std::invalid_argument>([] { PacketSchema({{"type", types::NONE}}); },
            "Schema with no tag was accepted");
        requireThrows<std::invalid_argument>([] { PacketSchema({{"tag", "missing-type"}}); },
            "Schema with no type was accepted");
        requireThrows<std::invalid_argument>([] {
            PacketSchema({{"tag", "invalid-range"}, {"type", types::VARINT}, {"data_min", 2}, {"data_max", 1}});
        }, "Inverted schema bounds were accepted");
        requireThrows<std::invalid_argument>([] {
            PacketSchema({{"tag", "invalid-enum"}, {"type", types::ENUMS}});
        }, "Enum schema with no values was accepted");

        const PacketCollection schemas({
            PacketSchema({{"tag", "none"}, {"type", types::NONE}}),
            PacketSchema({{"tag", "raw"}, {"type", types::RAW}}),
            PacketSchema({{"tag", "ascii"}, {"type", types::STRINGS_ASCII}}),
            PacketSchema({{"tag", "unicode"}, {"type", types::STRINGS_UTF16}}),
            PacketSchema({{"tag", "enum"}, {"type", types::ENUMS},
                          {"enum_values", PacketItems{false, std::string("ready")}}}),
            PacketSchema({{"tag", "byte"}, {"type", types::BYTES}}),
            PacketSchema({{"tag", "ubyte"}, {"type", types::UBYTES}}),
            PacketSchema({{"tag", "short"}, {"type", types::SHORTS}}),
            PacketSchema({{"tag", "ushort"}, {"type", types::USHORTS}}),
            PacketSchema({{"tag", "int"}, {"type", types::VARINT}}),
            PacketSchema({{"tag", "uint"}, {"type", types::UVARINT}}),
            PacketSchema({{"tag", "deltas"}, {"type", types::DELTAS}, {"data_max", 3}}),
            PacketSchema({{"tag", "float"}, {"type", types::FLOATS}}),
            PacketSchema({{"tag", "double"}, {"type", types::DOUBLES}}),
            PacketSchema({{"tag", "bool"}, {"type", types::BOOLEANS}}),
            PacketSchema({{"tag", "hex"}, {"type", types::HEX}, {"data_max", 2}})
        });
        require(schemas.tag("int") == "int", "Packet tag lookup failed");
        requireThrows<std::invalid_argument>([&] { (void)schemas.tag("unknown"); }, "Unknown tag was accepted");
        requireThrows<std::invalid_argument>([&] { PacketCodec(PacketCollection({schemas[0], schemas[0]})); },
            "Duplicate packet tags were accepted");

        const PacketCodec codec(schemas);
        const auto roundtrip = [&](std::string_view tag, const PacketValue& value) {
            const auto packet = codec.decode(codec.encode(tag, value));
            if (packet.tag != tag || packet.value != value)
                throw std::runtime_error("Packet round trip failed for " + std::string(tag));
        };
        roundtrip("none", {});
        roundtrip("raw", PacketBytes{0, 128, 255});
        roundtrip("ascii", std::string("hello"));
        roundtrip("unicode", std::string("snowman \xe2\x98\x83"));
        roundtrip("enum", std::string("ready"));
        roundtrip("byte", std::int64_t{-128});
        roundtrip("ubyte", std::uint64_t{255});
        roundtrip("short", std::int64_t{-32768});
        roundtrip("ushort", std::uint64_t{65535});
        roundtrip("int", std::int64_t{-41});
        roundtrip("uint", std::uint64_t{123456});
        roundtrip("deltas", PacketItems{std::int64_t{100}, std::int64_t{102}, std::int64_t{99}});
        roundtrip("float", 1.25f);
        roundtrip("double", -1.25);
        roundtrip("bool", true);
        roundtrip("hex", std::string("00ff"));

        require(codec.encode("int", std::int64_t{41}) == PacketBytes({10, 82}),
            "VARINT packet ID or payload changed");
        requireThrows<std::invalid_argument>([&] { (void)codec.encode("unknown", {}); },
            "Unknown outbound tag was accepted");
        requireThrows<std::runtime_error>([&] { (void)codec.encode("ubyte", std::uint64_t{256}); },
            "Out-of-range byte was accepted");
        requireThrows<std::runtime_error>([&] { (void)codec.encode("int", std::string("wrong type")); },
            "Wrong packet payload type was accepted");
        requireThrows<std::runtime_error>([&] { (void)codec.encode("deltas", std::int64_t{100}); },
            "Packet below minimum count was accepted");
        requireThrows<std::runtime_error>([&] { (void)codec.decode({}); },
            "Empty packet frame was accepted");
        requireThrows<std::runtime_error>([&] { (void)codec.decode(PacketBytes{0}); },
            "Reserved packet ID was accepted");
        requireThrows<std::runtime_error>([&] { (void)codec.decode(PacketBytes{255}); },
            "Unknown packet ID was accepted");
        requireThrows<std::runtime_error>([&] { (void)codec.decode(PacketBytes{10, 128}); },
            "Truncated VARINT packet was accepted");
    }

}
