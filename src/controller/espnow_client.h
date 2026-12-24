#pragma once

#include <array>
#include <cstdint>

#include "core/espnow_protocol.h"

namespace bigtrak::ctrl {

class EspNowClient {
public:
    bool begin();
    void stop();
    void update(uint32_t now_ms);

    bool sendProgram(const ProgramBuffer& buf, std::size_t count, uint32_t now_ms);
    bool sendAction(core::EspNowAction action, uint8_t arg, uint32_t now_ms);

    bool isConnected(uint32_t now_ms) const noexcept {
        return has_telemetry_ && (now_ms - last_rx_ms_) < 3000U;
    }
    bool hasPeer() const noexcept { return has_peer_; }
    bool pendingAck() const noexcept { return tx_pending_; }
    bool lastAckTimedOut() const noexcept { return last_ack_timed_out_; }
    bool consumeLinkUpEvent() noexcept {
        const bool v = link_up_event_;
        link_up_event_ = false;
        return v;
    }

    const core::TelemetrySnapshot& telemetry() const noexcept { return telem_; }
    bool roverI2cOk() const noexcept { return rover_i2c_ok_; }
    uint32_t lastRxAgeMs(uint32_t now_ms) const noexcept {
        return has_telemetry_ ? (now_ms - last_rx_ms_) : 99999U;
    }

private:
    bool initialized_{false};
    bool has_peer_{false};
    std::array<uint8_t, 6> peer_mac_{};
    bool has_telemetry_{false};
    bool link_up_event_{false};
    uint32_t last_rx_ms_{0};
    core::TelemetrySnapshot telem_{};
    bool rover_i2c_ok_{false};

    uint16_t next_seq_{1};
    bool tx_pending_{false};
    bool last_ack_timed_out_{false};
    uint16_t tx_seq_{0};
    uint8_t tx_attempts_{0};
    uint32_t last_tx_ms_{0};
    uint8_t tx_buf_[sizeof(core::EspNowRunPacket)]{};
    std::size_t tx_len_{0};

    void ensurePeer(const uint8_t* mac);
    void transmitCurrent(uint32_t now_ms);
};

} // namespace bigtrak::ctrl
