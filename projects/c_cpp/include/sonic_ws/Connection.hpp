#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace sonic_ws {

    class ClientConnection {
    public:

        uint8_t id;
        std::string name;

        ClientConnection() = default;

        raw_send(const std::vector<uint8_t>& data) const;

    };

}
