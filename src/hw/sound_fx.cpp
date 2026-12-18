#include "hw/sound_fx.h"

#include <M5Unified.h>

namespace bigtrak::hw {

namespace {
// 16 zero samples @ 16 kHz = 1 ms per repeat; wakes ES8311 + AW8737 amp silently
// before the first audible note so short chimes are not clipped at the start.
constexpr int16_t kSilence[16] = {};
constexpr int kSpkChannel = 0;
} // namespace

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
        if (!M5.Speaker.isPlaying(kSpkChannel)) {
            M5.Speaker.playRaw(kSilence, 16, 16000, false, 65, kSpkChannel, true);
            next_step_ms_ = now_ms + 60;
        } else {
            next_step_ms_ = now_ms;
        }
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
            M5.Speaker.tone(1320, 65, kSpkChannel, true);
            active_ = SoundEffect::None;
            break;

        case SoundEffect::Go:
            if (step_ == 0) {
                M5.Speaker.tone(880, 110, kSpkChannel, true);
                next_step_ms_ = now_ms + 105;
                ++step_;
            } else if (step_ == 1) {
                M5.Speaker.tone(1320, 110, kSpkChannel, true);
                next_step_ms_ = now_ms + 105;
                ++step_;
            } else {
                M5.Speaker.tone(1760, 190, kSpkChannel, true);
                active_ = SoundEffect::None;
            }
            break;

        case SoundEffect::Clear:
            if (step_ == 0) {
                M5.Speaker.tone(660, 115, kSpkChannel, true);
                next_step_ms_ = now_ms + 110;
                ++step_;
            } else {
                M5.Speaker.tone(440, 190, kSpkChannel, true);
                active_ = SoundEffect::None;
            }
            break;

        case SoundEffect::Error:
            if (step_ == 0) {
                M5.Speaker.tone(240, 120, kSpkChannel, true);
                next_step_ms_ = now_ms + 115;
                ++step_;
            } else if (step_ == 1) {
                M5.Speaker.playRaw(kSilence, 16, 16000, false, 65, kSpkChannel, true);
                next_step_ms_ = now_ms + 60;
                ++step_;
            } else {
                M5.Speaker.tone(200, 180, kSpkChannel, true);
                active_ = SoundEffect::None;
            }
            break;

        case SoundEffect::FireShot: {
            constexpr uint16_t kSweepHz[] = {2400, 1950, 1500, 1050, 650};
            if (step_ < 5) {
                M5.Speaker.tone(kSweepHz[step_], 40, kSpkChannel, true);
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
