#include "controller/power_batt.h"

#include <Arduino.h>
#include <algorithm>
#include <cmath>

#include "controller/board_pins.h"

namespace bigtrak::ctrl {

namespace {
// Realistic single-cell LiPo discharge curve (mV -> %)
int8_t mvToPct(int16_t mv) noexcept {
    struct Point { int16_t mv; int8_t pct; };
    static constexpr Point kCurve[] = {
        {3300,   0},
        {3500,   5},
        {3620,  15},
        {3700,  30},
        {3760,  45},
        {3820,  60},
        {3900,  75},
        {4000,  88},
        {4100,  96},
        {4180, 100},
    };
    if (mv <= kCurve[0].mv) return 0;
    const std::size_t n = sizeof(kCurve) / sizeof(kCurve[0]);
    if (mv >= kCurve[n - 1].mv) return 100;
    for (std::size_t i = 1; i < n; ++i) {
        if (mv <= kCurve[i].mv) {
            const int32_t span_mv  = kCurve[i].mv - kCurve[i - 1].mv;
            const int32_t span_pct = kCurve[i].pct - kCurve[i - 1].pct;
            const int32_t pct = kCurve[i - 1].pct + ((mv - kCurve[i - 1].mv) * span_pct) / span_mv;
            return static_cast<int8_t>(std::clamp<int32_t>(pct, 0, 100));
        }
    }
    return 100;
}
} // namespace

const char* PowerBatt::chargeStateStr(CtrlChargeState st) noexcept {
    switch (st) {
        case CtrlChargeState::Charging:    return "CHG";
        case CtrlChargeState::Full:        return "FULL";
        case CtrlChargeState::Discharging: return "DIS";
        default:                           return "EST";
    }
}

void PowerBatt::begin() {
    // Drive HIGH before pinMode(OUTPUT) to avoid a momentary LOW glitch on boot
    digitalWrite(pins::kPowerHold, HIGH);
    pinMode(pins::kPowerHold, OUTPUT);
    digitalWrite(pins::kPowerHold, HIGH);

    pinMode(pins::kPowerKey, INPUT_PULLUP);
    analogReadResolution(12);
    analogSetPinAttenuation(pins::kBatteryAdc, ADC_11db);

    sampleOnce();
    const uint32_t now_ms = millis();
    last_sample_ms_ = now_ms;
    last_trend_ms_  = now_ms;
    mv_hist_[0]     = batt_.mv;
    hist_idx_       = 1 % kTrendSlots;
    hist_count_     = 1;
    updateTrend(now_ms);
}

void PowerBatt::sampleOnce() {
    uint32_t sum_mv = 0;
    for (int i = 0; i < 4; ++i) {
        sum_mv += analogReadMilliVolts(pins::kBatteryAdc);
    }
    const float raw_vbat_mv = static_cast<float>(sum_mv) * 3.0f / 4.0f;
    if (ema_mv_ <= 100.0f) {
        ema_mv_ = raw_vbat_mv;
    } else {
        ema_mv_ = ema_mv_ * 0.8f + raw_vbat_mv * 0.2f;
    }
    batt_.mv  = static_cast<int16_t>(std::lround(ema_mv_));
    batt_.pct = mvToPct(batt_.mv);
}

void PowerBatt::updateTrend(uint32_t now_ms) {
    if ((now_ms - last_trend_ms_) >= 5000U) {
        last_trend_ms_      = now_ms;
        mv_hist_[hist_idx_] = batt_.mv;
        hist_idx_           = (hist_idx_ + 1U) % kTrendSlots;
        if (hist_count_ < kTrendSlots) {
            ++hist_count_;
        }
    }

    // Oldest sample in the ring buffer (up to ~30s ago)
    const std::size_t oldest_idx = (hist_count_ < kTrendSlots) ? 0 : hist_idx_;
    const int16_t ref_mv = mv_hist_[oldest_idx];
    batt_.delta_mv = static_cast<int16_t>(batt_.mv - ref_mv);

    if (batt_.mv >= 4175 && batt_.delta_mv >= -6) {
        batt_.state = CtrlChargeState::Full;
    } else if (hist_count_ >= 2 && batt_.delta_mv >= 6) {
        batt_.state = CtrlChargeState::Charging;
    } else if (hist_count_ >= 2 && batt_.delta_mv <= -6) {
        batt_.state = CtrlChargeState::Discharging;
    } else {
        batt_.state = CtrlChargeState::Unknown;
    }
}

void PowerBatt::update(uint32_t now_ms) {
    if ((now_ms - last_sample_ms_) >= 1000U) {
        last_sample_ms_ = now_ms;
        sampleOnce();
        updateTrend(now_ms);
    }

    const bool key_down = (digitalRead(pins::kPowerKey) == LOW);
    if (key_down) {
        if (!key_was_down_) {
            key_was_down_      = true;
            key_pressed_event_ = true;
            key_down_ms_       = now_ms;
        } else if (!key_off_triggered_ && (now_ms - key_down_ms_) >= 2000U) {
            key_off_triggered_ = true;
        }
    } else {
        key_was_down_ = false;
    }
}

bool PowerBatt::powerOff() {
    Serial.println("[PWR] Latch LOW -> power off");
    Serial.flush();
    digitalWrite(pins::kPowerHold, LOW);
    delay(300);

    // If we are still executing here, USB VBUS is keeping the board alive.
    // Re-latch HIGH so unplugging USB later doesn't cause an unexpected shutdown.
    digitalWrite(pins::kPowerHold, HIGH);
    key_off_triggered_ = false;
    Serial.println("[PWR] Still powered (USB connected) -> re-latched HIGH");
    return false;
}

} // namespace bigtrak::ctrl
