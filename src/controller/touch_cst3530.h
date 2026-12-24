#pragma once

#include <cstdint>

namespace bigtrak::ctrl {

struct TouchPoint {
    int16_t x{0};
    int16_t y{0};
    bool pressed{false};
    bool just_pressed{false};
    bool just_released{false};
};

class TouchCst3530 {
public:
    bool begin();
    TouchPoint poll(uint32_t now_ms);
    bool isDetected() const noexcept { return detected_; }

private:
    bool detected_{false};
    bool raw_down_{false};
    bool debounced_down_{false};
    uint32_t last_seen_down_ms_{0};
    int16_t last_x_{0};
    int16_t last_y_{0};

    bool readRawPoint(int16_t& x_out, int16_t& y_out, bool& down_out);
    bool writeReg32(uint32_t reg);
    bool readReg32(uint32_t reg, uint8_t* data, std::size_t len);
};

} // namespace bigtrak::ctrl
