#pragma once

#include <cstdint>
#include <memory>

#include "../packets/PacketCollection.hpp"
#include "../util/Utils.hpp"

struct swb_listener;

namespace sonic_ws {

    using ServerSettings = utils::Properties<
        int,
        std::string,
        bool,
        packets::PacketCollection
    >;

    class Server {

        struct ListenerDeleter {
            void operator()(swb_listener* listener) const noexcept;
        };

        std::uint16_t _port;
        utils::IPv4 _host{};

        packets::PacketCollection _cp, _sp;
        std::unique_ptr<swb_listener, ListenerDeleter> _listener;

    public:

        explicit Server(const ServerSettings& settings);

        [[nodiscard]] std::uint16_t port() const { return _port; }
        [[nodiscard]] utils::IPv4 host() const { return _host; }
        [[nodiscard]] packets::PacketCollection client_packets() const { return _cp; }
        [[nodiscard]] packets::PacketCollection server_packets() const { return _sp; }

        void listen();
        void close() noexcept;

        [[nodiscard]] bool isListening() const noexcept;

        ~Server();

    };

}
