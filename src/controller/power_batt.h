#pragma once

#include <array>
#include <cstdint>

namespace bigtrak::ctrl {

enum class CtrlChargeState : uint8_t {
    Unknown = 0,
    Discharging,
    Charging,
    Full
};

struct CtrlBattery {
    int8_t pct{100};
    int16_t mv{0};
    int16_t delta_mv{0}; // vs ~20s ago
    CtrlChargeState state{CtrlChargeState::Unknown};
};

class PowerBatt {
public:
    void begin();
    void update(uint32_t now_ms);
    bool powerOff(); // Returns false if USB is still keeping the board alive

    CtrlBattery battery() const noexcept { return batt_; }
    bool powerKeyDown() const noexcept { return key_was_down_; }
    bool powerKeyHeldOff() const noexcept { return key_off_triggered_; }
    bool consumePowerKeyPressedEvent() noexcept {
        const bool v = key_pressed_event_;
        key_pressed_event_ = false;
        return v;
    }

    static const char* chargeStateStr(CtrlChargeState st) noexcept;

private:
    static constexpr std::size_t kTrendSlots = 6; // 6 * 5s = 30s history
    std::array<int16_t, kTrendSlots> mv_hist_{};
    std::size_t hist_idx_{0};
    std::size_t hist_count_{0};
    uint32_t last_trend_ms_{0};

    CtrlBattery batt_{};
    uint32_t last_sample_ms_{0};
    uint32_t key_down_ms_{0};
    bool key_was_down_{false};
    bool key_pressed_event_{false};
    bool key_off_triggered_{false};
    float ema_mv_{0.0f};

    void sampleOnce();
    void updateTrend(uint32_t now_ms);
};

} // namespace bigtrak::ctrl
