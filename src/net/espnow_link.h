#pragma once

#include <array>
#include <cstdint>

#include "app_state.h"
#include "core/telemetry.h"

namespace bigtrak::net {

class EspNowLink {
public:
    bool begin();
    void poll(AppContext& ctx);
    void broadcastTelemetry(const core::TelemetrySnapshot& snap,
                            bool i2c_ok,
                            uint32_t now_ms);
    bool hasPeer() const noexcept { return has_peer_; }

private:
    bool initialized_{false};
    bool has_peer_{false};
    std::array<uint8_t, 6> peer_mac_{};
    bool has_last_seq_{false};
    uint16_t last_seq_{0};
    uint16_t tx_seq_{0};
    uint32_t last_telem_ms_{0};

    void ensurePeer(const uint8_t* mac);
    void sendAck(const uint8_t* mac, uint16_t seq, bool ok, bool running);
};

} // namespace bigtrak::net
