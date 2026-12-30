#include "sonic_ws/Connection.hpp"

#include <stdexcept>

#include "detail/backend.h"

namespace sonic_ws {

    Connection::Connection(swb_socket* socket) noexcept : _socket(socket) {}

    void Connection::SocketDeleter::operator()(swb_socket* socket) const noexcept {
        swb_socket_free(socket);
    }

    bool Connection::raw_send(std::span<const std::uint8_t> data) const {
        if (isClosed() || _closing)
            return false;

        const auto status = swb_send(_socket.get(), SWB_BINARY, data.data(), data.size());
        if (status == SWB_AGAIN || status == SWB_CLOSED)
            return false;
        if (status != SWB_OK)
            throw std::runtime_error(swb_last_error());
        return true;
    }

    bool Connection::close(std::uint16_t code, std::string_view reason) {
        if (isClosed() || _closing)
            return true;

        const auto status = swb_close(_socket.get(), code,
            reinterpret_cast<const std::uint8_t*>(reason.data()), reason.size());
        if (status == SWB_AGAIN)
            return false;
        if (status != SWB_OK && status != SWB_CLOSED)
            throw std::runtime_error(swb_last_error());

        _closing = true;
        return true;
    }

    std::optional<Connection::Event> Connection::poll(std::uint32_t wait_ms) {
        if (isClosed())
            return std::nullopt;

        swb_event_t* raw_event = nullptr;
        const auto status = swb_poll(_socket.get(), wait_ms, &raw_event);
        if (status == SWB_AGAIN || status == SWB_TIMEOUT)
            return std::nullopt;
        if (status == SWB_CLOSED) {
            _socket.reset();
            return std::nullopt;
        }
        if (status != SWB_OK)
            throw std::runtime_error(swb_last_error());

        const std::unique_ptr<swb_event_t, decltype(&swb_event_free)> event(raw_event, swb_event_free);
        std::uint32_t kind;
        std::uint16_t code;
        const std::uint8_t* data;
        std::size_t size;
        if (swb_event_view(event.get(), &kind, &code, &data, &size) != SWB_OK)
            throw std::runtime_error(swb_last_error());

        EventKind event_kind;
        switch (kind) {
            case SWB_BINARY: event_kind = EventKind::Binary; break;
            case SWB_TEXT: event_kind = EventKind::Text; break;
            case SWB_CLOSE: event_kind = EventKind::Close; break;
            case SWB_ERROR: event_kind = EventKind::Error; break;
            default: throw std::runtime_error("Unknown WebSocket event kind");
        }
        if (event_kind == EventKind::Close || event_kind == EventKind::Error)
            _socket.reset();

        return Event{event_kind, code, {data, data + size}};
    }

    bool Connection::isClosed() const noexcept {
        return _socket == nullptr;
    }
}
