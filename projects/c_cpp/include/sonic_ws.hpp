#pragma once

#include "sonic_ws.h"

namespace sonic {

    [[nodiscard]]
    inline uint32_t version() noexcept {
        return sonic_ws_version();
    }

}