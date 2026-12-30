#pragma once

#include <cstdint>
#include <memory>
#include <mutex>
#include <thread>

#include "../packets/PacketCollection.hpp"
#include "../util/Utils.hpp"
#include "ServerConnection.hpp"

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
        mutable std::mutex _lifecycle;
        std::shared_ptr<swb_listener> _listener;
        std::function<void(server::ServerConnection)> _connect_handler;
        std::jthread _worker;

        static void run(std::stop_token stop, std::shared_ptr<swb_listener> listener,
                        const std::shared_ptr<const packets::PacketCodec>& inbound,
                        const std::shared_ptr<const packets::PacketCodec>& outbound,
                        const std::function<void(server::ServerConnection)>& handler);

    public:

        explicit Server(const ServerSettings& settings);

        [[nodiscard]] std::uint16_t port() const { return _port; }
        [[nodiscard]] utils::IPv4 host() const { return _host; }
        [[nodiscard]] packets::PacketCollection client_packets() const { return _cp; }
        [[nodiscard]] packets::PacketCollection server_packets() const { return _sp; }

        // Register before listen(). Callbacks run on the server worker.
        void on_connect(std::function<void(server::ServerConnection)> handler);
        void listen();
        void close() noexcept;

        [[nodiscard]] bool isListening() const noexcept;

        ~Server();

    };

}
