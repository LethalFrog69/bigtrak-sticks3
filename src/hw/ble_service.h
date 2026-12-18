#pragma once

#include <cstddef>
#include <cstdint>

#include "core/telemetry.h"

class NimBLEServer;

namespace bigtrak::hw {

class BleService {
public:
    void begin(const char* device_name);
    [[nodiscard]] bool shouldNotify(uint32_t now_ms) const noexcept;
    void notifyTelemetry(const core::TelemetrySnapshot& snap, uint32_t now_ms);
    bool popCommand(char* out, std::size_t cap) noexcept;

private:
    NimBLEServer* server_{nullptr};
    uint32_t last_notify_ms_{0};
};

} // namespace bigtrak::hw
