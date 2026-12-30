#include "../../../include/sonic_ws/server/Server.hpp"

#include <stdexcept>
#include <string>

#include "detail/backend.h"

namespace sonic_ws {
    Server::Server(const ServerSettings &settings) {
        auto sub = utils::substitution::env(settings);

        int rawPort = 25565;
        std::string rawHost = "0.0.0.0";

        sub.optional("port", rawPort, 25565,
            utils::substitution::range<1, 65535>,
            "must be between 1 and 65535");

        sub.optional("host", rawHost, std::string("0.0.0.0"),
            utils::nonEmpty, "cannot be empty");

        sub.require("client_packets", _cp);
        sub.require("server_packets", _sp);

        sub.verify("Invalid server configuration:");

        _port = static_cast<std::uint16_t>(rawPort);
        _host = utils::parseIPv4(rawHost);
    }

    void Server::listen() {
        if (isListening())
            return;

        const auto address = std::to_string(_host[0]) + "." +
            std::to_string(_host[1]) + "." + std::to_string(_host[2]) + "." +
            std::to_string(_host[3]) + ":" + std::to_string(_port);
        constexpr swb_options_t options = SWB_OPTIONS_DEFAULT;
        swb_listener_t* listener = nullptr;
        if (swb_listen(reinterpret_cast<const std::uint8_t*>(address.data()),
                       address.size(), &options, &listener) != SWB_OK)
            throw std::runtime_error("Could not listen on " + address + ": " + swb_last_error());

        _listener.reset(listener);
    }

    void Server::close() noexcept {
        _listener.reset();
    }

    bool Server::isListening() const noexcept {
        return _listener != nullptr;
    }

    void Server::ListenerDeleter::operator()(swb_listener* listener) const noexcept {
        swb_listener_free(listener);
    }

    Server::~Server() = default;

}
