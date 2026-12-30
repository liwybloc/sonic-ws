#include "sonic_ws/client/Client.hpp"

#include <stdexcept>
#include <string>

#include "detail/backend.h"
#include "detail/packet_codec.hpp"
#include "sonic_ws/util/Substitution.hpp"

namespace sonic_ws {
    Client::Client(const ClientSettings &settings) {
        using namespace utils;

        auto sub = substitution::env(settings);

        int rawPort;
        std::string rawHost;
        packets::PacketCollection client_packets, server_packets;

        sub.optional("port", rawPort, 3001,
            utils::substitution::range<1, 65535>,
            "must be between 1 and 65535");

        sub.optional("host", rawHost, std::string("0.0.0.0"),
            nonEmpty, "cannot be empty");
        sub.optional("client_packets", client_packets, {});
        sub.optional("server_packets", server_packets, {});

        sub.verify("Invalid client configuration:");

        _port = static_cast<std::uint16_t>(rawPort);
        _host = parseIPv4(rawHost);
        _client_packets = std::make_shared<packets::PacketCodec>(client_packets);
        _server_packets = std::make_shared<packets::PacketCodec>(server_packets);
    }

    client::ClientConnection& Client::connect() {
        if (isConnected())
            return _connection;

        const auto url = "ws://" + std::to_string(_host[0]) + "." +
            std::to_string(_host[1]) + "." + std::to_string(_host[2]) + "." +
            std::to_string(_host[3]) + ":" + std::to_string(_port);
        constexpr swb_options_t options = SWB_OPTIONS_DEFAULT;
        swb_socket_t* socket = nullptr;
        if (swb_connect(reinterpret_cast<const std::uint8_t*>(url.data()),
                        url.size(), &options, &socket) != SWB_OK)
            throw std::runtime_error("Could not connect to " + url + ": " + swb_last_error());

        _connection = client::ClientConnection(socket);
        _connection.setPacketCodecs(_server_packets, _client_packets);
        return _connection;
    }

}
