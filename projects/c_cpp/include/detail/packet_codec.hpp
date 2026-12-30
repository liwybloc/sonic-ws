#pragma once

#include <memory>
#include <span>
#include <string_view>

#include "sonic_ws/packets/PacketCollection.hpp"

struct swb_schema;

namespace sonic_ws::packets {

    class PacketCodec {
        struct SchemaDeleter {
            void operator()(swb_schema* schema) const noexcept;
        };

        struct Entry {
            std::string tag;
            int data_max;
            std::unique_ptr<swb_schema, SchemaDeleter> schema;
        };

        std::vector<Entry> _entries;

    public:
        explicit PacketCodec(const PacketCollection& packets);

        [[nodiscard]] bool empty() const noexcept { return _entries.empty(); }
        [[nodiscard]] PacketBytes encode(std::string_view tag, const PacketValue& value) const;
        [[nodiscard]] Packet decode(std::span<const std::uint8_t> frame) const;
    };

}
