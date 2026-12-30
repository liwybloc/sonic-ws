#include "detail/packet_codec.hpp"

#include <algorithm>
#include <iterator>
#include <stdexcept>

#include "detail/backend.h"

namespace sonic_ws::packets {
    namespace {

        using Value = std::unique_ptr<swb_value_t, decltype(&swb_value_free)>;

        void check(swb_status_t status) {
            if (status != SWB_OK)
                throw std::runtime_error(swb_last_error());
        }

        void write(std::monostate, swb_value_t** out) { check(swb_value_undefined(out)); }
        void write(bool value, swb_value_t** out) { check(swb_value_bool(value, out)); }
        void write(std::int64_t value, swb_value_t** out) { check(swb_value_i64(value, out)); }
        void write(std::uint64_t value, swb_value_t** out) { check(swb_value_u64(value, out)); }
        void write(float value, swb_value_t** out) { check(swb_value_f32(value, out)); }
        void write(double value, swb_value_t** out) { check(swb_value_f64(value, out)); }

        void write(const std::string& value, swb_value_t** out) {
            check(swb_value_string(reinterpret_cast<const std::uint8_t*>(value.data()), value.size(), out));
        }

        void write(const PacketBytes& value, swb_value_t** out) {
            check(swb_value_bytes(value.data(), value.size(), out));
        }

        template<typename Variant>
        Value to_value(const Variant& value);

        Value to_array(const PacketItems& items) {
            swb_value_t* raw = nullptr;
            check(swb_value_array(&raw));
            Value array(raw, swb_value_free);
            for (const auto& item : items)
                check(swb_array_push(array.get(), to_value(item).get()));
            return array;
        }

        void write(const PacketItems& items, swb_value_t** out) {
            *out = to_array(items).release();
        }

        template<typename Variant>
        Value to_value(const Variant& value) {
            swb_value_t* raw = nullptr;
            std::visit([&raw](const auto& item) { write(item, &raw); }, value);
            return Value(raw, swb_value_free);
        }

        template<typename T>
        T read(const swb_value_t* value, swb_status_t (*getter)(const swb_value_t*, T*)) {
            T result{};
            check(getter(value, &result));
            return result;
        }

        std::span<const std::uint8_t> view(const swb_value_t* value) {
            const std::uint8_t* data;
            std::size_t size;
            check(swb_value_view(value, &data, &size));
            return {data, size};
        }

        PacketScalar read_scalar(const swb_value_t* value, std::uint32_t kind) {
            switch (kind) {
                case SWB_NULL:
                case SWB_UNDEFINED: return std::monostate{};
                case SWB_BOOL: return read(value, swb_value_get_bool) != 0;
                case SWB_I64: return read(value, swb_value_get_i64);
                case SWB_U64: return read(value, swb_value_get_u64);
                case SWB_F32: return read(value, swb_value_get_f32);
                case SWB_F64: return read(value, swb_value_get_f64);
                case SWB_STRING: {
                    const auto data = view(value);
                    return std::string(reinterpret_cast<const char*>(data.data()), data.size());
                }
                default: throw std::runtime_error("Unexpected SonicWS packet value");
            }
        }

        PacketValue promote(PacketScalar value) {
            return std::visit([](auto&& item) -> PacketValue { return std::move(item); }, std::move(value));
        }

        PacketValue read_value(const swb_value_t* value, int data_max) {
            const auto kind = read(value, swb_value_kind);
            if (kind == SWB_BYTES) {
                const auto bytes = view(value);
                return PacketBytes(bytes.begin(), bytes.end());
            }
            if (kind != SWB_ARRAY)
                return promote(read_scalar(value, kind));

            PacketItems items;
            const auto count = read(value, swb_value_len);
            items.reserve(count);
            for (std::size_t index = 0; index < count; ++index) {
                swb_value_t* raw = nullptr;
                check(swb_array_get(value, index, &raw));
                const Value item(raw, swb_value_free);
                items.push_back(read_scalar(item.get(), read(item.get(), swb_value_kind)));
            }
            if (data_max == 1 && items.size() == 1)
                return promote(std::move(items.front()));
            return items;
        }
    }

    void PacketCodec::SchemaDeleter::operator()(swb_schema* schema) const noexcept {
        swb_schema_free(schema);
    }

    PacketCodec::PacketCodec(const PacketCollection& packets) {
        if (packets.size() > 255)
            throw std::invalid_argument("A packet collection supports at most 255 packets");
        _entries.reserve(packets.size());
        for (const auto& packet : packets) {
            if (std::ranges::any_of(_entries, [&](const Entry& entry) { return entry.tag == packet.tag; }))
                throw std::invalid_argument("Duplicate packet tag: " + packet.tag);
            if (packet.data_min < 0 || packet.data_max < packet.data_min)
                throw std::invalid_argument("Invalid packet bounds: " + packet.tag);

            Value enums(nullptr, swb_value_free);
            if (packet.type == types::ENUMS)
                enums = to_array(packet.enum_values);
            const swb_field_t field{static_cast<std::uint8_t>(packet.type),
                static_cast<std::uint64_t>(packet.data_min),
                static_cast<std::uint64_t>(packet.data_max), enums.get()};
            swb_schema_t* raw = nullptr;
            check(swb_schema_create(reinterpret_cast<const std::uint8_t*>(packet.tag.data()),
                packet.tag.size(), &field, 1, 0, 0, &raw));
            std::unique_ptr<swb_schema, SchemaDeleter> schema(raw);
            _entries.push_back(Entry{packet.tag, packet.data_max, std::move(schema)});
        }
    }

    PacketBytes PacketCodec::encode(std::string_view tag, const PacketValue& value) const {
        const auto entry = std::ranges::find(_entries, tag, &Entry::tag);
        if (entry == _entries.end())
            throw std::invalid_argument("Unknown outbound packet: " + std::string(tag));

        swb_buffer_t* raw = nullptr;
        check(swb_encode(entry->schema.get(), to_value(value).get(), &raw));
        const std::unique_ptr<swb_buffer_t, decltype(&swb_buffer_free)> encoded(raw, swb_buffer_free);
        const std::uint8_t* data;
        std::size_t size;
        check(swb_buffer_view(encoded.get(), &data, &size));
        PacketBytes frame;
        frame.reserve(size + 1);
        frame.push_back(static_cast<std::uint8_t>(std::distance(_entries.begin(), entry) + 1));
        frame.insert(frame.end(), data, data + size);
        return frame;
    }

    Packet PacketCodec::decode(std::span<const std::uint8_t> frame) const {
        if (frame.empty() || frame.front() == 0 || frame.front() > _entries.size())
            throw std::runtime_error("Unknown inbound packet ID");
        const auto& entry = _entries[frame.front() - 1];
        const auto payload = frame.subspan(1);
        swb_value_t* raw = nullptr;
        check(swb_decode(entry.schema.get(), payload.data(), payload.size(), &raw));
        const Value value(raw, swb_value_free);
        return {entry.tag, read_value(value.get(), entry.data_max)};
    }
}
