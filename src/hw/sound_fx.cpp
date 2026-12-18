#include "hw/sound_fx.h"

#include <M5Unified.h>

namespace bigtrak::hw {

bool SoundFx::begin(uint8_t volume) noexcept {
    const bool ok = M5.Speaker.begin();
    M5.Speaker.setVolume(volume);
    return ok;
}

void SoundFx::play(SoundEffect fx, uint32_t /*now_ms*/) noexcept {
    if (muted_.load(std::memory_order_acquire) || fx == SoundEffect::None) {
        return;
    }
    pending_fx_.store(static_cast<uint8_t>(fx), std::memory_order_release);
}

void SoundFx::update(uint32_t now_ms) noexcept {
    const uint8_t queued = pending_fx_.exchange(0, std::memory_order_acq_rel);
    if (queued != 0 && !muted_.load(std::memory_order_acquire)) {
        active_ = static_cast<SoundEffect>(queued);
        step_ = 0;
        next_step_ms_ = now_ms;
    }

    if (muted_.load(std::memory_order_acquire)) {
        active_ = SoundEffect::None;
        return;
    }
    if (active_ == SoundEffect::None) {
        return;
    }
    if (static_cast<int32_t>(now_ms - next_step_ms_) < 0) {
        return;
    }

    switch (active_) {
        case SoundEffect::KeyPress:
            M5.Speaker.tone(1320, 35);
            active_ = SoundEffect::None;
            break;

        case SoundEffect::Go:
            if (step_ == 0) {
                M5.Speaker.tone(880, 70);
                next_step_ms_ = now_ms + 85;
                ++step_;
            } else {
                M5.Speaker.tone(1760, 120);
                active_ = SoundEffect::None;
            }
            break;

        case SoundEffect::Clear:
            if (step_ == 0) {
                M5.Speaker.tone(660, 60);
                next_step_ms_ = now_ms + 75;
                ++step_;
            } else {
                M5.Speaker.tone(440, 110);
                active_ = SoundEffect::None;
            }
            break;

        case SoundEffect::Error:
            if (step_ == 0 || step_ == 1) {
                M5.Speaker.tone(220, 90);
                next_step_ms_ = now_ms + 130;
                ++step_;
            } else {
                active_ = SoundEffect::None;
            }
            break;

        case SoundEffect::FireShot: {
            constexpr uint16_t kSweepHz[] = {2400, 1950, 1500, 1050, 650};
            if (step_ < 5) {
                M5.Speaker.tone(kSweepHz[step_], 32);
                next_step_ms_ = now_ms + 36;
                ++step_;
            } else {
                active_ = SoundEffect::None;
            }
            break;
        }

        case SoundEffect::None:
        default:
            active_ = SoundEffect::None;
            break;
    }
}

} // namespace bigtrak::hw
